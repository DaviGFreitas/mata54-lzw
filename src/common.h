/* common.h
 * Coisas usadas tanto na compressao quanto na descompressao.
 */
#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>
#include <stdint.h>

/* Monta a string de um codigo seguindo os prefixos ate chegar num byte.
 * Como a gente anda de tras pra frente, a string e escrita no FIM do buf.
 * Retorna o tamanho n, e a string fica em buf[cap-n .. cap-1]. */
static inline size_t lzw_expand(uint32_t code, const uint16_t *prefix,
                                const uint8_t *suffix, uint8_t *buf, size_t cap)
{
    size_t pos = cap;
    while (code >= 256u) {
        buf[--pos] = suffix[code];
        code = prefix[code];
    }
    buf[--pos] = (uint8_t)code;
    return cap - pos;
}

void lzw_header_encode(unsigned char hdr[16], int min_bits, int max_bits,
                       int strategy, uint64_t original_size);

/* funcoes pra imprimir no modo debug */
int dbg_print_str(const uint8_t *s, size_t n);   /* retorna quantas colunas usou */
int dbg_print_char(uint8_t c);
void dbg_pad(int n);

#endif
