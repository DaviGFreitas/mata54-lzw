/* hashdict.h
 * Tabela hash que a gente fez pro dicionario do compressor.
 *
 * A chave e o par (codigo do prefixo, byte), juntado num inteiro so:
 *     chave = (prefixo << 8) | byte
 * O prefixo tem no maximo 16 bits, entao a chave cabe em 24 bits.
 * O valor e o codigo da entrada.
 *
 * - enderecamento aberto, dois vetores (keys e vals) de tamanho 2^17,
 *   entao a tabela nunca fica mais que metade cheia (max 65536 codigos)
 * - em keys guardamos chave+1 pra que 0 signifique posicao vazia
 * - hash multiplicativo (constante de Knuth 2654435761), pegando os
 *   bits de cima do resultado
 * - colisao: sondagem linear (tenta a proxima posicao)
 * - nao tem remocao, no reset zera tudo com memset
 */
#ifndef HASHDICT_H
#define HASHDICT_H

#include <stdint.h>

typedef struct {
    uint32_t *keys;
    uint32_t *vals;
    uint32_t  mask;   /* tamanho - 1 */
    int       bits;   /* tamanho = 2^bits */
} HashDict;

int  hd_init(HashDict *h, int bits);   /* -1 se faltar memoria */
void hd_free(HashDict *h);
void hd_clear(HashDict *h);

static inline uint32_t hd_key(uint32_t prefix, uint32_t byte)
{
    return (prefix << 8) | byte;
}

static inline uint32_t hd_slot(const HashDict *h, uint32_t key)
{
    return (uint32_t)(key * 2654435761u) >> (32 - h->bits);
}

/* devolve o codigo de (prefix, byte) ou -1 se nao tiver */
static inline int32_t hd_find(const HashDict *h, uint32_t prefix, uint32_t byte)
{
    uint32_t key = hd_key(prefix, byte) + 1u;
    uint32_t i = hd_slot(h, key - 1u);
    while (h->keys[i] != 0) {
        if (h->keys[i] == key)
            return (int32_t)h->vals[i];
        i = (i + 1u) & h->mask;
    }
    return -1;
}

/* so chama se o par ainda nao estiver na tabela */
static inline void hd_insert(HashDict *h, uint32_t prefix, uint32_t byte, uint32_t code)
{
    uint32_t key = hd_key(prefix, byte);
    uint32_t i = hd_slot(h, key);
    while (h->keys[i] != 0)
        i = (i + 1u) & h->mask;
    h->keys[i] = key + 1u;
    h->vals[i] = code;
}

#endif
