#include "bitio.h"

void br_init(ByteReader *r, FILE *fp)
{
    r->fp = fp;
    r->pos = r->len = 0;
    r->error = 0;
}

void bw_init(ByteWriter *w, FILE *fp)
{
    w->fp = fp;
    w->len = 0;
    w->error = 0;
}

int bw_flush(ByteWriter *w)
{
    if (w->len > 0) {
        if (fwrite(w->buf, 1, w->len, w->fp) != w->len)
            w->error = 1;
        w->len = 0;
    }
    return w->error ? -1 : 0;
}

void bw_write(ByteWriter *w, const unsigned char *data, size_t n)
{
    for (size_t i = 0; i < n; i++)
        bw_put(w, data[i]);
}

void bitw_init(BitWriter *bw, ByteWriter *out)
{
    bw->out = out;
    bw->acc = 0;
    bw->nbits = 0;
}

/* Coloca o codigo no final do acumulador e vai tirando bytes completos
 * pela esquerda. Antes da chamada sempre sobram menos de 8 bits, e o
 * codigo tem no maximo 16, entao nunca passa de 24 bits uteis. O que
 * sobra la em cima no acc e lixo, mas a mascara 0xFF ignora. */
void bitw_put(BitWriter *bw, uint32_t code, int width)
{
    bw->acc = (bw->acc << width) | (code & ((1u << width) - 1u));
    bw->nbits += width;
    while (bw->nbits >= 8) {
        bw->nbits -= 8;
        bw_put(bw->out, (unsigned char)((bw->acc >> bw->nbits) & 0xFFu));
    }
}

void bitw_flush(BitWriter *bw)
{
    if (bw->nbits > 0) {
        /* os bits que sobraram vao pra parte alta do byte, resto fica 0 */
        bw_put(bw->out, (unsigned char)((bw->acc << (8 - bw->nbits)) & 0xFFu));
        bw->nbits = 0;
    }
    bw->acc = 0;
}

void bitr_init(BitReader *br, ByteReader *in)
{
    br->in = in;
    br->acc = 0;
    br->nbits = 0;
}

/* mesma ideia da escrita, so que ao contrario */
int bitr_get(BitReader *br, int width, uint32_t *code)
{
    while (br->nbits < width) {
        int b = br_get(br->in);
        if (b < 0)
            return 0;
        br->acc = (br->acc << 8) | (uint64_t)b;
        br->nbits += 8;
    }
    br->nbits -= width;
    *code = (uint32_t)((br->acc >> br->nbits) & ((1u << width) - 1u));
    return 1;
}
