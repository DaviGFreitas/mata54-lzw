#include "common.h"
#include "lzw.h"

#include <stdarg.h>
#include <stdio.h>

static char g_error[256] = "erro desconhecido";

void lzw_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_error, sizeof g_error, fmt, ap);
    va_end(ap);
}

const char *lzw_last_error(void)
{
    return g_error;
}

/* cabecalho: "LZW", versao, bits inicial, bits maximo, estrategia,
 * 1 byte reservado e o tamanho original em 8 bytes (big-endian) */
void lzw_header_encode(unsigned char hdr[16], int min_bits, int max_bits,
                       int strategy, uint64_t original_size)
{
    hdr[0] = LZW_MAGIC0;
    hdr[1] = LZW_MAGIC1;
    hdr[2] = LZW_MAGIC2;
    hdr[3] = LZW_VERSION;
    hdr[4] = (unsigned char)min_bits;
    hdr[5] = (unsigned char)max_bits;
    hdr[6] = (unsigned char)strategy;
    hdr[7] = 0;
    for (int i = 0; i < 8; i++)
        hdr[8 + i] = (unsigned char)(original_size >> (56 - 8 * i));
}

/* debug */

#define DBG_MAX_SHOWN 32   /* string maior que isso aparece cortada */

/* bytes que nao dao pra imprimir aparecem como \n, \xHH etc */
static int print_byte(uint8_t c)
{
    switch (c) {
    case '\n': return printf("\\n");
    case '\r': return printf("\\r");
    case '\t': return printf("\\t");
    case '\\': return printf("\\\\");
    default:
        if (c >= 32 && c < 127)
            return printf("%c", c);
        return printf("\\x%02X", c);
    }
}

int dbg_print_str(const uint8_t *s, size_t n)
{
    int cols = printf("\"");
    size_t shown = n > DBG_MAX_SHOWN ? DBG_MAX_SHOWN : n;
    for (size_t i = 0; i < shown; i++)
        cols += print_byte(s[i]);
    if (shown < n)
        cols += printf("...(%zu bytes)", n);
    cols += printf("\"");
    return cols;
}

int dbg_print_char(uint8_t c)
{
    int cols = printf("'");
    cols += print_byte(c);
    cols += printf("'");
    return cols;
}

void dbg_pad(int n)
{
    if (n <= 0) n = 1;
    printf("%*s", n, "");
}
