/* decompress.c - descompressao LZW
 *
 * Aqui o dicionario e so dois vetores indexados pelo codigo:
 *   prefix[codigo] = codigo do prefixo
 *   suffix[codigo] = ultimo byte
 * Pra pegar a string de um codigo e so seguir os prefixos (lzw_expand).
 *
 * O descompressor fica um passo atras do compressor: quando le o codigo
 * atual ele cria a entrada (anterior, primeiro byte do atual), que e a
 * entrada que o compressor criou logo depois de mandar o anterior.
 * Por isso pode acontecer de chegar um codigo que ainda nao existe aqui
 * (caso KwKwK, ex: ABABABA ou AAAA). Nesse caso a string e
 * anterior + primeiro byte do anterior.
 */
#include "lzw.h"
#include "bitio.h"
#include "common.h"

#include <stdlib.h>

typedef struct {
    uint16_t *prefix;
    uint8_t  *suffix;
    uint8_t  *strbuf;
    size_t    cap;
    uint32_t  next_code;
    uint32_t  limit;
    int       max_bits;
    int       last_width;
    int       debug;
    unsigned long step;
} Decoder;

#define COL_STEP 7
#define COL_READ 13
#define COL_STR  36

static void dbg_header(const Decoder *d, uint64_t size)
{
    printf("=== LZW: descompressao ===\n");
    printf("cabecalho: largura inicial %d bits, maxima %d bits, estrategia "
           "RESET, tamanho original %llu bytes\n\n",
           LZW_MIN_BITS, d->max_bits, (unsigned long long)size);
    printf("%-*s%-*s%-*s%s\n", COL_STEP, "passo", COL_READ, "lido(bits)",
           COL_STR, "string", "nova entrada");
}

static void dbg_line_start(Decoder *d, uint32_t code, int width)
{
    int cols;
    d->step++;
    cols = printf("%lu", d->step);
    dbg_pad(COL_STEP - cols);
    cols = printf("%u (%d)", code, width);
    dbg_pad(COL_READ - cols);
}

static void dbg_entry(Decoder *d, uint32_t code)
{
    size_t n = lzw_expand(code, d->prefix, d->suffix, d->strbuf, d->cap);
    printf("%u = (%u, ", code, d->prefix[code]);
    dbg_print_char(d->suffix[code]);
    printf(") ");
    dbg_print_str(d->strbuf + d->cap - n, n);
}

/* le os 16 bytes do cabecalho e confere se esta tudo certo */
static int read_header(ByteReader *r, int *max_bits, uint64_t *size)
{
    unsigned char h[LZW_HEADER_SIZE];
    for (int i = 0; i < LZW_HEADER_SIZE; i++) {
        int b = br_get(r);
        if (b < 0) {
            lzw_set_error("arquivo comprimido malformado: cabecalho incompleto");
            return LZW_ERR_FORMAT;
        }
        h[i] = (unsigned char)b;
    }
    if (h[0] != LZW_MAGIC0 || h[1] != LZW_MAGIC1 || h[2] != LZW_MAGIC2) {
        lzw_set_error("arquivo comprimido malformado: identificador (magic) invalido");
        return LZW_ERR_FORMAT;
    }
    if (h[3] != LZW_VERSION) {
        lzw_set_error("versao de formato nao suportada: %u", h[3]);
        return LZW_ERR_FORMAT;
    }
    if (h[4] != LZW_MIN_BITS || h[5] < 12 || h[5] > LZW_MAX_BITS_SUPPORTED ||
        h[6] != LZW_STRATEGY_RESET) {
        lzw_set_error("arquivo comprimido malformado: parametros invalidos no "
                      "cabecalho (min=%u, max=%u, estrategia=%u)", h[4], h[5], h[6]);
        return LZW_ERR_FORMAT;
    }
    *max_bits = h[5];
    *size = 0;
    for (int i = 0; i < 8; i++)
        *size = (*size << 8) | h[8 + i];
    return LZW_OK;
}

int lzw_decompress(FILE *in, FILE *out, int debug)
{
    int rc = LZW_OK;
    Decoder d = {0};
    ByteReader *reader = malloc(sizeof *reader);
    ByteWriter *writer = malloc(sizeof *writer);
    BitReader bits;
    uint64_t expected = 0, total = 0;

    if (!reader || !writer) {
        lzw_set_error("memoria insuficiente");
        rc = LZW_ERR_MEMORY;
        goto done;
    }
    br_init(reader, in);
    bw_init(writer, out);

    rc = read_header(reader, &d.max_bits, &expected);
    if (rc != LZW_OK) goto done;

    d.limit = 1u << d.max_bits;
    d.cap = d.limit + 1;   /* nenhuma string passa de limit bytes */
    d.debug = debug;
    d.last_width = LZW_MIN_BITS;
    d.prefix = malloc(d.limit * sizeof *d.prefix);
    d.suffix = malloc(d.limit * sizeof *d.suffix);
    d.strbuf = malloc(d.cap);
    if (!d.prefix || !d.suffix || !d.strbuf) {
        lzw_set_error("memoria insuficiente");
        rc = LZW_ERR_MEMORY;
        goto done;
    }
    if (debug) dbg_header(&d, expected);

    bitr_init(&bits, reader);
    d.next_code = LZW_FIRST_FREE;
    int have_prev = 0;        /* fica 0 no comeco e depois de um CLEAR */
    uint32_t prev = 0;
    uint8_t prev_first = 0;   /* primeiro byte da string de prev */

    for (;;) {
        /* tem que usar a mesma largura que o compressor usou. Como ele esta
         * uma entrada na frente (quando ja tem um codigo anterior), soma 1 */
        int width = lzw_width_for(d.next_code + (have_prev ? 1u : 0u), d.max_bits);
        uint32_t code;
        if (debug && width != d.last_width)
            printf("       ** largura dos codigos: %d -> %d bits **\n",
                   d.last_width, width);
        d.last_width = width;

        if (!bitr_get(&bits, width, &code)) {
            lzw_set_error("arquivo comprimido malformado: dados truncados "
                          "(codigo EOF nao encontrado)");
            rc = LZW_ERR_FORMAT;
            goto done;
        }

        if (code == LZW_EOF) {
            if (debug) { dbg_line_start(&d, code, width); printf("<fim>\n"); }
            break;
        }
        if (code == LZW_CLEAR) {
            if (debug) {
                dbg_line_start(&d, code, width);
                printf("<CLEAR>  ** dicionario reiniciado com as raizes **\n");
            }
            d.next_code = LZW_FIRST_FREE;
            have_prev = 0;
            continue;
        }

        if (!have_prev) {
            /* primeiro codigo (ou primeiro depois do CLEAR) tem que ser um byte */
            if (code >= LZW_NUM_ROOTS) {
                lzw_set_error("arquivo comprimido malformado: codigo inicial "
                              "%u nao e um byte", code);
                rc = LZW_ERR_FORMAT;
                goto done;
            }
            bw_put(writer, (uint8_t)code);
            total++;
            if (debug) {
                dbg_line_start(&d, code, width);
                uint8_t byte = (uint8_t)code;
                int cols = dbg_print_str(&byte, 1);
                dbg_pad(COL_STR - cols);
                printf("-\n");
            }
            prev = code;
            prev_first = (uint8_t)code;
            have_prev = 1;
            continue;
        }

        int kwkwk = 0;
        uint8_t first;
        if (code < d.next_code) {
            /* caso normal, o codigo ja existe */
            size_t n = lzw_expand(code, d.prefix, d.suffix, d.strbuf, d.cap);
            first = d.strbuf[d.cap - n];
            if (d.next_code < d.limit) {
                d.prefix[d.next_code] = (uint16_t)prev;
                d.suffix[d.next_code] = first;
                d.next_code++;
            }
        } else if (code == d.next_code && d.next_code < d.limit) {
            /* KwKwK: cria a entrada antes e depois usa ela normalmente */
            kwkwk = 1;
            first = prev_first;
            d.prefix[d.next_code] = (uint16_t)prev;
            d.suffix[d.next_code] = first;
            d.next_code++;
        } else {
            lzw_set_error("arquivo comprimido malformado: codigo %u invalido "
                          "(proximo codigo livre: %u)", code, d.next_code);
            rc = LZW_ERR_FORMAT;
            goto done;
        }

        size_t n = lzw_expand(code, d.prefix, d.suffix, d.strbuf, d.cap);
        const uint8_t *s = d.strbuf + d.cap - n;
        total += n;
        if (total > expected) {
            lzw_set_error("arquivo comprimido malformado: dados excedem o "
                          "tamanho original indicado no cabecalho");
            rc = LZW_ERR_FORMAT;
            goto done;
        }
        bw_write(writer, s, n);

        if (debug) {
            dbg_line_start(&d, code, width);
            int cols = dbg_print_str(s, n);
            if (kwkwk) cols += printf(" [KwKwK]");
            dbg_pad(COL_STR - cols);
            dbg_entry(&d, d.next_code - 1);
            printf("\n");
        }

        prev = code;
        prev_first = first;
    }

    /* conferencias finais */
    if (total != expected) {
        lzw_set_error("arquivo comprimido malformado: %llu bytes decodificados, "
                      "mas o cabecalho indica %llu", (unsigned long long)total,
                      (unsigned long long)expected);
        rc = LZW_ERR_FORMAT;
        goto done;
    }
    /* depois do EOF so pode ter o resto do ultimo byte (zeros) */
    if (br_get(reader) >= 0) {
        lzw_set_error("arquivo comprimido malformado: dados apos o codigo EOF");
        rc = LZW_ERR_FORMAT;
        goto done;
    }
    if (reader->error) {
        lzw_set_error("erro de leitura do arquivo de entrada");
        rc = LZW_ERR_IO;
        goto done;
    }
    if (bw_flush(writer) != 0) {
        lzw_set_error("erro de escrita no arquivo de saida");
        rc = LZW_ERR_IO;
        goto done;
    }
    if (debug)
        printf("\n%llu bytes restaurados\n", (unsigned long long)total);

done:
    free(d.prefix);
    free(d.suffix);
    free(d.strbuf);
    free(reader);
    free(writer);
    return rc;
}
