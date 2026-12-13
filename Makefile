# Trabalho LZW - MATA54
# make       -> compila o lzw_tool
# make test  -> roda os testes
# make clean -> apaga os .o e o executavel

CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -pedantic

SRC = src/main.c src/compress.c src/decompress.c src/bitio.c src/hashdict.c src/common.c
OBJ = $(SRC:.c=.o)
HDR = src/lzw.h src/bitio.h src/hashdict.h src/common.h

lzw_tool: $(OBJ)
	$(CC) $(CFLAGS) -o lzw_tool $(OBJ)

src/%.o: src/%.c $(HDR)
	$(CC) $(CFLAGS) -c -o $@ $<

test: lzw_tool
	bash tests/run_tests.sh

clean:
	rm -f $(OBJ) lzw_tool

.PHONY: test clean
