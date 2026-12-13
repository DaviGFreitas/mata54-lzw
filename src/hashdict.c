#include "hashdict.h"

#include <stdlib.h>
#include <string.h>

int hd_init(HashDict *h, int bits)
{
    size_t size = (size_t)1 << bits;
    h->bits = bits;
    h->mask = (uint32_t)(size - 1);
    h->keys = calloc(size, sizeof *h->keys);   /* calloc ja deixa tudo vazio */
    h->vals = malloc(size * sizeof *h->vals);
    if (!h->keys || !h->vals) {
        hd_free(h);
        return -1;
    }
    return 0;
}

void hd_free(HashDict *h)
{
    free(h->keys);
    free(h->vals);
    h->keys = h->vals = NULL;
}

void hd_clear(HashDict *h)
{
    memset(h->keys, 0, ((size_t)h->mask + 1) * sizeof *h->keys);
}
