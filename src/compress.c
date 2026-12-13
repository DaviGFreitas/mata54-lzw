/* compress.c - compressao LZW
 *
 * Ideia do algoritmo (w e o codigo da maior sequencia que ja conhecemos):
 *   w = primeiro byte
 *   pra cada byte c:
 *     se (w,c) esta no dicionario, w = codigo de (w,c)
 *     senao: emite w, adiciona (w,c), se encheu emite CLEAR e limpa; w = c
 *   no fim emite w e depois EOF
 *
 * O dicionario e a tabela hash de hashdict.h, com chave (prefixo, byte).
 */
#include "lzw.h"
#include "bitio.h"
#include "common.h"
#include "hashdict.h"

#include <stdlib.h>

typedef struct {
    HashDict  hash;
    uint16_t *prefix;     /* prefix/suffix so sao usados pra imprimir no debug */
    uint8_t  *suffix;
    uint8_t  *strbuf;
    uint32_t  next_code;  /* proximo codigo livre */
    uint32_t  limit;      /* 2^max_bits */
    int       max_bits;
    int       last_width;
    int       debug;
    unsigned long step;
    BitWriter bits;
} Encoder;

/* larguras das colunas no debug */
#define COL_STEP   7
#define COL_STR    28
#define COL_EMIT   14

static void dbg_header(const Encoder *e)
{
    printf("=== LZW: compressao ===\n");
    printf("largura inicial %d bits, maxima %d bits; dicionario cheio: RESET "
           "(CLEAR=%u); fim: EOF=%u; primeiro codigo livre: %u\n\n",
           LZW_MIN_BITS, e->max_bits, LZW_CLEAR, LZW_EOF, LZW_FIRST_FREE);
    printf("%-*s%-*s%-*s%s\n", COL_STEP, "passo", COL_STR, "string",
           COL_EMIT, "emite(bits)", "nova entrada");
}

static void dbg_emit_line(Encoder *e, uint32_t w, int width, int is_eof)
{
    int cols;
    e->step++;
    cols = printf("%lu", e->step);
    dbg_pad(COL_STEP - cols);
    if (is_eof) {
        cols = printf("<fim>");
    } else {
        size_t cap = e->limit + 1;
        size_t n = lzw_expand(w, e->prefix, e->suffix, e->strbuf, cap);
        cols = dbg_print_str(e->strbuf + cap - n, n);
    }
    dbg_pad(COL_STR - cols);
    cols = printf("%u (%d)", is_eof ? LZW_EOF : w, width);
    if (is_eof) cols += printf(" EOF");
    dbg_pad(COL_EMIT - cols);
}

static void dbg_new_entry(Encoder *e, uint32_t code)
{
    size_t cap = e->limit + 1;
    size_t n = lzw_expand(code, e->prefix, e->suffix, e->strbuf, cap);
    printf("%u = (%u, ", code, e->prefix[code]);
    dbg_print_char(e->suffix[code]);
    printf(") ");
    dbg_print_str(e->strbuf + cap - n, n);
    printf("\n");
}

static void emit(Encoder *e, uint32_t code, int width)
{
    if (e->debug && width != e->last_width)
        printf("       ** largura dos codigos: %d -> %d bits **\n",
               e->last_width, width);
    e->last_width = width;
    bitw_put(&e->bits, code, width);
}

static void dict_reset(Encoder *e)
{
    hd_clear(&e->hash);
    e->next_code = LZW_FIRST_FREE;
}

int lzw_compress(FILE *in, FILE *out, int debug)
{
    int rc = LZW_OK;
    Encoder e = {0};
    /* os buffers sao grandes (64KB), por isso malloc e nao na pilha */
    ByteReader *reader = malloc(sizeof *reader);
    ByteWriter *writer = malloc(sizeof *writer);

    e.max_bits = LZW_MAX_BITS;
    e.limit = 1u << e.max_bits;
    e.debug = debug;
    e.last_width = LZW_MIN_BITS;
    e.prefix = malloc(e.limit * sizeof *e.prefix);
    e.suffix = malloc(e.limit * sizeof *e.suffix);
    e.strbuf = debug ? malloc(e.limit + 1) : NULL;

    /* tabela com 2^17 posicoes, o dobro do numero maximo de codigos */
    if (!reader || !writer || !e.prefix || !e.suffix || (debug && !e.strbuf) ||
        hd_init(&e.hash, e.max_bits + 1) != 0) {
        lzw_set_error("memoria insuficiente");
        rc = LZW_ERR_MEMORY;
        goto done;
    }

    br_init(reader, in);
    bw_init(writer, out);
    bitw_init(&e.bits, writer);

    /* ainda nao sabemos o tamanho do arquivo, entao escrevemos 0 e
     * voltamos no final pra corrigir */
    unsigned char hdr[LZW_HEADER_SIZE];
    lzw_header_encode(hdr, LZW_MIN_BITS, e.max_bits, LZW_STRATEGY_RESET, 0);
    bw_write(writer, hdr, sizeof hdr);

    dict_reset(&e);
    if (debug) dbg_header(&e);

    uint64_t total = 0;
    int c = br_get(reader);
    if (c >= 0) {
        uint32_t w = (uint32_t)c;
        total = 1;
        while ((c = br_get(reader)) >= 0) {
            total++;
            int32_t found = hd_find(&e.hash, w, (uint32_t)c);
            if (found >= 0) {
                w = (uint32_t)found;
                continue;
            }

            int width = lzw_width_for(e.next_code, e.max_bits);
            if (debug) dbg_emit_line(&e, w, width, 0);
            emit(&e, w, width);

            uint32_t code = e.next_code++;
            hd_insert(&e.hash, w, (uint32_t)c, code);
            e.prefix[code] = (uint16_t)w;
            e.suffix[code] = (uint8_t)c;
            if (debug) dbg_new_entry(&e, code);

            if (e.next_code == e.limit) {
                /* encheu: manda o CLEAR (com 16 bits) e volta pras raizes */
                int cw = lzw_width_for(e.next_code, e.max_bits);
                if (debug)
                    printf("       ** dicionario cheio (%u codigos): emite "
                           "CLEAR=%u (%d bits) e reinicia com as raizes **\n",
                           e.limit, LZW_CLEAR, cw);
                emit(&e, LZW_CLEAR, cw);
                dict_reset(&e);
            }
            w = (uint32_t)c;
        }
        int width = lzw_width_for(e.next_code, e.max_bits);
        if (debug) { dbg_emit_line(&e, w, width, 0); printf("-\n"); }
        emit(&e, w, width);
    }
    if (reader->error) {
        lzw_set_error("erro de leitura do arquivo de entrada");
        rc = LZW_ERR_IO;
        goto done;
    }

    /* EOF: aqui usamos next_code+1 porque quando o descompressor ler
     * esse codigo ele ja vai ter adicionado a entrada do ultimo codigo
     * (ele fica um passo atras). Se usasse next_code, quando o EOF cai
     * bem na hora de aumentar a largura os dois lados discordavam.
     * Se o arquivo for vazio nao tem esse passo extra. */
    {
        uint32_t n = e.next_code + (total > 0 ? 1u : 0u);
        int width = lzw_width_for(n, e.max_bits);
        if (debug) { dbg_emit_line(&e, 0, width, 1); printf("-\n"); }
        emit(&e, LZW_EOF, width);
    }
    bitw_flush(&e.bits);

    if (bw_flush(writer) != 0) {
        lzw_set_error("erro de escrita no arquivo de saida");
        rc = LZW_ERR_IO;
        goto done;
    }
    /* agora sim escreve o cabecalho com o tamanho certo */
    lzw_header_encode(hdr, LZW_MIN_BITS, e.max_bits, LZW_STRATEGY_RESET, total);
    if (fseek(out, 0, SEEK_SET) != 0 || fwrite(hdr, 1, sizeof hdr, out) != sizeof hdr) {
        lzw_set_error("erro ao gravar o cabecalho do arquivo de saida");
        rc = LZW_ERR_IO;
        goto done;
    }
    if (debug)
        printf("\n%llu bytes de entrada, %lu codigos emitidos (inclui EOF)\n",
               (unsigned long long)total, e.step);

done:
    hd_free(&e.hash);
    free(e.prefix);
    free(e.suffix);
    free(e.strbuf);
    free(reader);
    free(writer);
    return rc;
}
