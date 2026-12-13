#!/usr/bin/env bash
# Testes do lzw_tool
# Cria os arquivos numa pasta temporaria, comprime e descomprime cada um,
# compara com cmp/md5sum e mostra taxa e tempo. Depois testa os erros.
# Da pra passar mais arquivos: bash tests/run_tests.sh foto.jpg doc.pdf
# (o python3 so e usado pra gerar o BMP e o ZIP de teste)

set -u
cd "$(dirname "$0")/.."
TOOL=./lzw_tool
[ -x "$TOOL" ] || { echo "compile antes com 'make'"; exit 1; }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
FAIL=0

now() { date +%s.%N; }

# ---------------------------------------------------------------- geração
gen() {
    : > "$T/vazio.bin"
    printf 'X' > "$T/um_byte.bin"
    printf 'ABABABA' > "$T/ababa.txt"
    printf 'AAAA' > "$T/aaaa.txt"
    head -c 5000000 /dev/zero | tr '\0' 'a' > "$T/repetido_5MB.txt"

    # texto: licenças + documentação em texto do sistema
    cat /usr/share/common-licenses/* 2>/dev/null > "$T/texto.txt"
    while [ "$(stat -c %s "$T/texto.txt")" -lt 2000000 ]; do
        cat /usr/share/common-licenses/* src/*.c >> "$T/texto.txt" 2>/dev/null
    done

    # código-fonte: cabeçalhos C do sistema (~10 MB)
    find /usr/include -name '*.h' -type f 2>/dev/null | sort | xargs cat 2>/dev/null \
        | head -c 10000000 > "$T/codigo_fonte.h"

    # imagem BMP 24 bits (1024x768) gerada com a biblioteca padrão
    python3 - "$T/imagem.bmp" <<'EOF'
import struct, sys, math
w, h = 1024, 768
row = (w * 3 + 3) & ~3
data = bytearray()
for y in range(h):
    r = bytearray()
    for x in range(w):
        cx, cy = x - 512, y - 384
        if cx*cx + cy*cy < 200*200: px = (40, 40, 220)
        elif (x // 64 + y // 64) % 2: px = (230, 230, 230)
        else: px = (x * 255 // w, y * 255 // h, 120)
        r += bytes(px)
    r += b'\0' * (row - w * 3)
    data += r
hdr = b'BM' + struct.pack('<IHHI', 54 + len(data), 0, 0, 54)
dib = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0)
open(sys.argv[1], 'wb').write(hdr + dib + data)
EOF

    # ZIP (já comprimido) do código-fonte
    python3 - "$T/codigo_fonte.h" "$T/arquivo.zip" <<'EOF'
import zipfile, sys
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[1], 'codigo_fonte.h')
EOF

    # JPG e PDF existentes no sistema, se houver
    j=$(find /usr/share -iname '*.jpg' -size +20k 2>/dev/null | head -1)
    [ -n "$j" ] && cp "$j" "$T/imagem.jpg"
    p=$(find /usr/share -iname '*.pdf' -size +20k 2>/dev/null | head -1)
    [ -n "$p" ] && cp "$p" "$T/documento.pdf"

    # binário executável (~5 MB) e aleatório de 20 MB (enche o dicionário
    # muitas vezes; pior caso do LZW)
    find /usr/bin -type f -size +100k 2>/dev/null | sort | xargs cat 2>/dev/null \
        | head -c 5000000 > "$T/executaveis.bin"
    head -c 20000000 /dev/urandom > "$T/aleatorio_20MB.bin"
    # texto grande de 20 MB
    while [ "$(stat -c %s "$T/codigo_fonte.h")" -gt 0 ] && \
          [ "$(stat -c %s "$T/texto_20MB.txt" 2>/dev/null || echo 0)" -lt 20000000 ]; do
        cat "$T/codigo_fonte.h" "$T/texto.txt" >> "$T/texto_20MB.txt"
    done
    truncate -s 20000000 "$T/texto_20MB.txt"

    for f in "$@"; do cp "$f" "$T/"; done
}

# ---------------------------------------------------------------- ida-e-volta
roundtrip() {
    local f=$1 name
    name=$(basename "$f")
    local t0 t1 t2
    t0=$(now)
    if ! "$TOOL" --com "$f" "$f.lzw"; then
        echo "FALHA  $name: compressao retornou erro"; FAIL=1; return
    fi
    t1=$(now)
    if ! "$TOOL" --desc "$f.lzw" "$f.out"; then
        echo "FALHA  $name: descompressao retornou erro"; FAIL=1; return
    fi
    t2=$(now)
    local ok="ok"
    cmp -s "$f" "$f.out" || ok="DIFERENTE"
    [ "$(md5sum < "$f")" = "$(md5sum < "$f.out")" ] || ok="DIFERENTE"
    [ "$ok" = ok ] || FAIL=1
    local o c
    o=$(stat -c %s "$f"); c=$(stat -c %s "$f.lzw")
    awk -v n="$name" -v o="$o" -v c="$c" -v a="$t0" -v b="$t1" -v d="$t2" -v ok="$ok" \
        'BEGIN { r = (o > 0) ? sprintf("%.3f", c / o) : "  -  ";
                 printf "%-22s %11d %11d %7s %7.2fs %7.2fs  %s\n", n, o, c, r, b-a, d-b, ok }'
}

# ---------------------------------------------------------------- erros
expect_fail() {
    local desc=$1; shift
    if "$@" >/dev/null 2>"$T/err"; then
        echo "FALHA  erro nao detectado: $desc"; FAIL=1
    else
        echo "ok     $desc (codigo $?): $(head -1 "$T/err")"
    fi
}

echo "Gerando arquivos de teste em $T ..."
gen "$@"

echo
printf "%-22s %11s %11s %7s %8s %8s  %s\n" arquivo original comprimido taxa t_com t_desc cmp/md5
for f in "$T"/*; do
    case "$f" in *.lzw|*.out|*/err) continue;; esac
    roundtrip "$f"
done

echo
echo "Debug (ABABABA) ida-e-volta:"
"$TOOL" --debug --com "$T/ababa.txt" "$T/d.lzw" > /dev/null && \
"$TOOL" --debug --desc "$T/d.lzw" "$T/d.out" > /dev/null && \
cmp -s "$T/ababa.txt" "$T/d.out" && echo "ok     --debug gera os mesmos arquivos" || { echo "FALHA  debug"; FAIL=1; }

echo
echo "Tratamento de erros:"
expect_fail "sem parametros"            "$TOOL"
expect_fail "modo invalido"             "$TOOL" --zip "$T/texto.txt" "$T/x"
expect_fail "debug depois do modo"      "$TOOL" --com --debug "$T/texto.txt" "$T/x"
expect_fail "entrada inexistente"       "$TOOL" --com "$T/nao_existe" "$T/x"
expect_fail "desc de arquivo nao-LZW"   "$TOOL" --desc "$T/texto.txt" "$T/x"
expect_fail "desc de arquivo vazio"     "$TOOL" --desc "$T/vazio.bin" "$T/x"
head -c 1000 "$T/texto.txt.lzw" > "$T/trunc.lzw"
expect_fail "desc de arquivo truncado"  "$TOOL" --desc "$T/trunc.lzw" "$T/x"
cp "$T/texto.txt.lzw" "$T/lixo.lzw"; printf 'lixo' >> "$T/lixo.lzw"
expect_fail "dados apos o EOF"          "$TOOL" --desc "$T/lixo.lzw" "$T/x"
cp "$T/texto.txt.lzw" "$T/corrompido.lzw"
printf '\xff\xff\xff\xff' | dd of="$T/corrompido.lzw" bs=1 seek=40 conv=notrunc 2>/dev/null
expect_fail "dados corrompidos"         "$TOOL" --desc "$T/corrompido.lzw" "$T/x"

echo
if [ $FAIL -eq 0 ]; then echo "TODOS OS TESTES PASSARAM"; else echo "HOUVE FALHAS"; fi
exit $FAIL
