/* main.c
 * uso: ./lzw_tool [--debug] <--com|--desc> <entrada> <saida>
 */
#include "lzw.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static void usage(const char *prog)
{
    fprintf(stderr,
            "uso: %s [--debug] <MODO> <arquivo_entrada> <arquivo_saida>\n"
            "  MODO:\n"
            "    --com    comprime arquivo_entrada em arquivo_saida\n"
            "    --desc   descomprime arquivo_entrada em arquivo_saida\n"
            "  --debug    (opcional, antes do modo) imprime o rastro do algoritmo\n",
            prog);
}

int main(int argc, char **argv)
{
    const char *prog = argc > 0 ? argv[0] : "lzw_tool";
    int debug = 0;
    int arg = 1;

    /* --debug, se tiver, vem antes do modo */
    if (argc > arg && strcmp(argv[arg], "--debug") == 0) {
        debug = 1;
        arg++;
    }
    if (argc - arg != 3) {
        fprintf(stderr, "erro: numero de parametros invalido\n");
        usage(prog);
        return 2;
    }

    const char *mode = argv[arg];
    const char *in_path = argv[arg + 1];
    const char *out_path = argv[arg + 2];
    int compress;
    if (strcmp(mode, "--com") == 0) {
        compress = 1;
    } else if (strcmp(mode, "--desc") == 0) {
        compress = 0;
    } else {
        fprintf(stderr, "erro: modo invalido '%s'\n", mode);
        usage(prog);
        return 2;
    }

    FILE *in = fopen(in_path, "rb");
    if (!in) {
        fprintf(stderr, "erro: nao foi possivel abrir '%s': %s\n",
                in_path, strerror(errno));
        return 1;
    }
    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "erro: nao foi possivel criar '%s': %s\n",
                out_path, strerror(errno));
        fclose(in);
        return 1;
    }

    int rc = compress ? lzw_compress(in, out, debug)
                      : lzw_decompress(in, out, debug);

    fclose(in);
    if (fclose(out) != 0 && rc == LZW_OK) {
        lzw_set_error("erro ao fechar o arquivo de saida");
        rc = LZW_ERR_IO;
    }
    if (debug) fflush(stdout);

    if (rc != LZW_OK) {
        fprintf(stderr, "erro: %s\n", lzw_last_error());
        remove(out_path);   /* apaga a saida pela metade */
        return rc == LZW_ERR_FORMAT ? 3 : 1;
    }
    return 0;
}
