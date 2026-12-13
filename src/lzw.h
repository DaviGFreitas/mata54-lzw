/* lzw.h
 * Constantes e funcoes principais do compressor LZW.
 * Usamos codigos de tamanho variavel (9 ate 16 bits) e, quando o
 * dicionario enche, ele e limpo (reset) com o codigo CLEAR.
 */
#ifndef LZW_H
#define LZW_H

#include <stdint.h>
#include <stdio.h>

/* codigos especiais */
#define LZW_NUM_ROOTS   256u   /* 0..255 sao os bytes */
#define LZW_CLEAR       256u   /* avisa que o dicionario foi limpo */
#define LZW_EOF         257u   /* fim dos dados */
#define LZW_FIRST_FREE  258u   /* primeiro codigo que pode ser usado */

#define LZW_MIN_BITS    9
#define LZW_MAX_BITS    16     /* largura maxima que o compressor usa */
#define LZW_MAX_BITS_SUPPORTED 16

/* cabecalho tem 16 bytes (ver README) */
#define LZW_HEADER_SIZE 16
#define LZW_MAGIC0 'L'
#define LZW_MAGIC1 'Z'
#define LZW_MAGIC2 'W'
#define LZW_VERSION 0x01
#define LZW_STRATEGY_RESET 1

/* retornos */
enum {
    LZW_OK = 0,
    LZW_ERR_IO = 1,
    LZW_ERR_FORMAT = 2,   /* arquivo comprimido com problema */
    LZW_ERR_MEMORY = 3
};

/* Quantos bits precisa pra escrever um codigo, sabendo que o proximo
 * codigo livre e next_code. O maior codigo que pode sair e next_code-1,
 * entao a gente quer 2^w >= next_code. Fica entre 9 e max_bits. */
static inline int lzw_width_for(uint32_t next_code, int max_bits)
{
    int w = LZW_MIN_BITS;
    while (w < max_bits && (1u << w) < next_code)
        w++;
    return w;
}

int lzw_compress(FILE *in, FILE *out, int debug);
int lzw_decompress(FILE *in, FILE *out, int debug);

/* guarda a mensagem do ultimo erro pra o main imprimir */
const char *lzw_last_error(void);
void lzw_set_error(const char *fmt, ...);

#endif
