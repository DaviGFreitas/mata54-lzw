/* bitio.h
 * Leitura/escrita de bytes com buffer e leitura/escrita de codigos
 * de N bits. Os bits sao escritos do mais significativo pro menos
 * significativo (MSB first). Ex: com 12 bits, 0xABC e 0xDEF viram
 * os bytes AB CD EF.
 */
#ifndef BITIO_H
#define BITIO_H

#include <stdint.h>
#include <stdio.h>

#define BITIO_BUFSZ (1 << 16)   /* buffer de 64KB, ler byte a byte com fgetc ficava lento */

typedef struct {
    FILE *fp;
    unsigned char buf[BITIO_BUFSZ];
    size_t pos, len;
    int error;
} ByteReader;

void br_init(ByteReader *r, FILE *fp);

/* retorna o proximo byte ou -1 se acabou o arquivo */
static inline int br_get(ByteReader *r)
{
    if (r->pos == r->len) {
        r->len = fread(r->buf, 1, BITIO_BUFSZ, r->fp);
        r->pos = 0;
        if (r->len == 0) {
            if (ferror(r->fp)) r->error = 1;
            return -1;
        }
    }
    return r->buf[r->pos++];
}

typedef struct {
    FILE *fp;
    unsigned char buf[BITIO_BUFSZ];
    size_t len;
    int error;
} ByteWriter;

void bw_init(ByteWriter *w, FILE *fp);
int  bw_flush(ByteWriter *w);
static inline void bw_put(ByteWriter *w, unsigned char b)
{
    if (w->len == BITIO_BUFSZ) bw_flush(w);
    w->buf[w->len++] = b;
}
void bw_write(ByteWriter *w, const unsigned char *data, size_t n);

/* escrita de codigos */
typedef struct {
    ByteWriter *out;
    uint64_t acc;   /* bits que ainda nao foram escritos ficam aqui */
    int nbits;      /* quantos bits validos tem em acc */
} BitWriter;

void bitw_init(BitWriter *bw, ByteWriter *out);
void bitw_put(BitWriter *bw, uint32_t code, int width);
void bitw_flush(BitWriter *bw);   /* completa o ultimo byte com zeros */

/* leitura de codigos */
typedef struct {
    ByteReader *in;
    uint64_t acc;
    int nbits;
} BitReader;

void bitr_init(BitReader *br, ByteReader *in);
int bitr_get(BitReader *br, int width, uint32_t *code);  /* 0 se acabou */

#endif
