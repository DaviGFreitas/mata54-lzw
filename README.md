# Trabalho Prático - Compressão LZW

MATA54 - Algoritmos e Estruturas de Dados II - 2026.2 - Prof. George Lima

## Equipe

- Davi Guimarães de Freitas
- Augusto Cézar Ferreira Quadros

## Como compilar e rodar

Fizemos em C (C11), usando só a biblioteca padrão. Testamos no Ubuntu 24.04 com gcc 13.

```
make
```

Isso gera o executável `lzw_tool` na raiz do projeto. Para rodar:

```
./lzw_tool --com dados.txt dados.lzw
./lzw_tool --desc dados.lzw dados_restaurado.txt
./lzw_tool --debug --com teste.txt teste.lzw
./lzw_tool --debug --desc teste.lzw teste_restaurado.txt
```

Também tem `make test`, que roda o script `tests/run_tests.sh` com os testes que usamos, e `make clean`.

Se der algum erro o programa escreve a mensagem no stderr e sai com código diferente de zero: 1 para erro de arquivo (por exemplo, entrada que não existe), 2 para parâmetros errados e 3 para arquivo comprimido inválido. Nesses casos o arquivo de saída incompleto é apagado.

## Arquivos

- `src/main.c`: lê os parâmetros da linha de comando e chama a compressão ou a descompressão
- `src/compress.c`: compressor
- `src/decompress.c`: descompressor
- `src/hashdict.c` / `.h`: tabela hash do compressor
- `src/bitio.c` / `.h`: leitura e escrita com buffer e o empacotamento dos bits
- `src/common.c` / `.h`: cabeçalho, função que monta a string de um código, mensagens de erro e impressão do debug
- `src/lzw.h`: constantes
- `tests/run_tests.sh`: script de testes

## Versão implementada

Fizemos a versão com largura variável. Os códigos começam com 9 bits e vão aumentando até 16 bits, então o dicionário pode ter até 65536 códigos.

Os códigos 0 a 255 são os bytes. Reservamos o 256 como CLEAR (dicionário limpo) e o 257 como EOF (fim dos dados), então as entradas novas começam no 258.

A largura de cada código é a menor quantidade de bits (no mínimo 9, no máximo 16) que consegue representar todos os códigos que já existem. Se o próximo código livre é `next`, usamos a menor largura `w` com `2^w >= next` (função `lzw_width_for` em `lzw.h`).

O ponto mais chato foi fazer compressor e descompressor mudarem de largura no mesmo momento, já que o descompressor adiciona as entradas um passo atrás. Por isso, no descompressor calculamos a largura com `next + 1` quando já existe um código anterior. O EOF precisou de um cuidado a mais: o compressor escreve ele com a largura de `next + 1`, porque quando o descompressor for ler o EOF ele já vai ter adicionado a entrada do último código. Para garantir que isso estava certo, testamos todos os tamanhos de arquivo de 0 a 3000 bytes (dados aleatórios) e de 0 a 6000 bytes (só letras A e B), assim o EOF cai em todas as posições perto das trocas de largura.

## Estruturas de dados

### Compressão: tabela hash

Implementamos a nossa própria tabela hash. Cada entrada é identificada pelo par (código do prefixo, byte), e não pela string inteira. Juntamos os dois numa chave só, `(prefixo << 8) | byte`, que cabe em 24 bits. Com isso cada busca custa O(1) em média, não importa o tamanho da sequência.

- Usamos endereçamento aberto com dois vetores de 2^17 = 131072 posições: `keys` guarda a chave + 1 (0 quer dizer posição vazia) e `vals` guarda o código. Como são no máximo 65536 códigos, a tabela nunca passa de metade cheia.
- Função de hash: hash multiplicativo. Multiplicamos a chave por 2654435761 (constante sugerida pelo Knuth), em 32 bits, e pegamos os 17 bits mais altos.
- Colisões: sondagem linear, ou seja, se a posição está ocupada tenta a próxima.
- Quando o dicionário é limpo zeramos o vetor `keys` com memset.

Pensamos em usar uma trie, mas com um vetor de 256 filhos por nó ela ocuparia uns 64 MB, e com lista de filhos a busca fica mais lenta. A hash usa cerca de 1 MB.

O compressor também guarda os vetores `prefix` e `suffix`, mas eles só são usados para mostrar as strings no modo debug.

### Descompressão: vetores

Como os códigos são criados em sequência, no descompressor usamos dois vetores indexados pelo código: `prefix[código]` e `suffix[código]` (o último byte). Assim o acesso é O(1). Para escrever a string de um código seguimos os prefixos de trás pra frente, montando a string no fim de um buffer.

O caso KwKwK acontece quando chega um código que o descompressor ainda não criou (ele é igual ao próximo código livre). A string dele é a string do código anterior mais o primeiro byte dela mesma. Nesse caso criamos a entrada primeiro e depois usamos normalmente. Se chegar um código maior que o próximo livre, o arquivo é considerado inválido.

## Dicionário cheio

Escolhemos a estratégia de reset. Quando o compressor adiciona a última entrada (o código 65535), ele manda na hora o código CLEAR (256) com 16 bits e limpa o dicionário: sobram só os bytes 0 a 255, o próximo código volta a ser 258 e a largura volta a ser 9 bits.

Quando o descompressor lê o CLEAR ele faz a mesma coisa. Como o reset é avisado dentro do próprio arquivo, os dois lados limpam no mesmo ponto. A entrada 65535 nunca chega a ser usada pelo compressor, então não tem problema o descompressor não criá-la.

## Formato do arquivo comprimido

O arquivo começa com um cabeçalho de 16 bytes:

| Posição | Bytes | Conteúdo |
|---|---|---|
| 0 | 3 | "LZW" (4C 5A 57) |
| 3 | 1 | versão (1) |
| 4 | 1 | largura inicial (9) |
| 5 | 1 | largura máxima (16) |
| 6 | 1 | estratégia de dicionário cheio (1 = reset com CLEAR = 256) |
| 7 | 1 | não usado (0) |
| 8 | 8 | tamanho do arquivo original, big-endian |

Guardamos o tamanho original para conferir no final da descompressão: se o número de bytes gerados for diferente, damos erro.

Depois do cabeçalho vêm os códigos, cada um com a largura da regra acima. Os bits são escritos do mais significativo para o menos significativo (MSB first), e cada byte é preenchido a partir do bit 7. Por exemplo, com 12 bits os códigos 0xABC e 0xDEF ficam nos bytes AB CD EF.

Os dados terminam com o código EOF (257). Os bits que sobram no último byte ficam com zero. O descompressor dá erro se não encontrar o EOF, se tiver bytes sobrando depois dele, se o cabeçalho estiver errado ou se aparecer um código que não existe.

Exemplo para a entrada ABABABA (códigos 65, 66, 258, 260 e 257, todos com 9 bits):

```
4C 5A 57 01 09 10 01 00 00 00 00 00 00 00 00 07   <- cabeçalho
20 90 A0 50 48 08                                 <- dados
```

## Modo debug

Com `--debug` o programa faz a operação normalmente e mostra o passo a passo no stdout: a string atual, o código emitido ou lido (com a largura em bits) e a entrada nova do dicionário (índice, par prefixo/sufixo e a string). Também aparece quando a largura muda e quando o dicionário enche. Strings com mais de 32 bytes são cortadas, e bytes que não são imprimíveis aparecem como `\n`, `\xHH`, etc.

```
$ ./lzw_tool --debug --com ababa.txt ababa.lzw
passo  string                      emite(bits)   nova entrada
1      "A"                         65 (9)        258 = (65, 'B') "AB"
2      "B"                         66 (9)        259 = (66, 'A') "BA"
3      "AB"                        258 (9)       260 = (258, 'A') "ABA"
4      "ABA"                       260 (9)       -
5      <fim>                       257 (9) EOF   -

$ ./lzw_tool --debug --desc ababa.lzw ababa.out
passo  lido(bits)   string                              nova entrada
1      65 (9)       "A"                                 -
2      66 (9)       "B"                                 258 = (65, 'B') "AB"
3      258 (9)      "AB"                                259 = (66, 'A') "BA"
4      260 (9)      "ABA" [KwKwK]                       260 = (258, 'A') "ABA"
5      257 (9)      <fim>
```

Os números são diferentes do exemplo do enunciado porque nossas entradas novas começam em 258, não em 256.

## Testes e taxas de compressão

O `make test` cria os arquivos de teste, comprime e descomprime cada um, compara com o original usando `cmp` e `md5sum`, mede o tempo e testa as situações de erro. Dá para passar outros arquivos também: `bash tests/run_tests.sh foto.jpg`.

Rodamos no Ubuntu 24.04 (WSL) com gcc 13.3. A taxa é tamanho comprimido / tamanho original.

| Tipo | Arquivo | Original (bytes) | Comprimido (bytes) | Taxa | Tempo com. | Tempo desc. |
|---|---|---:|---:|---:|---:|---:|
| texto | licenças (GPL, Apache...) | 2258686 | 821991 | 0,364 | 0,05 s | 0,03 s |
| texto | texto e código, 20 MB | 20000000 | 6622712 | 0,331 | 0,38 s | 0,23 s |
| código-fonte | headers de /usr/include | 10000000 | 3367784 | 0,337 | 0,20 s | 0,12 s |
| BMP | imagem 1024x768, 24 bits | 2359350 | 640787 | 0,272 | 0,05 s | 0,03 s |
| executável | arquivos de /usr/bin | 5000000 | 3026532 | 0,605 | 0,12 s | 0,08 s |
| JPG | foto | 1390750 | 1689799 | 1,215 | 0,04 s | 0,03 s |
| PDF | documento | 147924 | 202260 | 1,367 | 0,01 s | 0,01 s |
| ZIP | zip do código-fonte | 1859120 | 2549241 | 1,371 | 0,06 s | 0,04 s |
| aleatório | /dev/urandom, 20 MB | 20000000 | 27487158 | 1,374 | 0,55 s | 0,38 s |
| borda | arquivo vazio | 0 | 18 | - | 0,01 s | 0,01 s |
| borda | 1 byte | 1 | 19 | 19,000 | 0,01 s | 0,01 s |
| borda | AAAA | 4 | 21 | 5,250 | 0,01 s | 0,01 s |
| borda | mesmo byte repetido, 5 MB | 5000000 | 4409 | 0,001 | 0,07 s | 0,03 s |

Em todos os casos o arquivo descomprimido ficou igual ao original.

Comentários sobre os resultados:

Texto, código-fonte e BMP ficaram com cerca de 1/3 do tamanho ou menos, porque têm muita repetição. O BMP comprimiu mais porque a imagem que geramos tem áreas grandes da mesma cor.

JPG, PDF, ZIP e o arquivo aleatório ficaram maiores (até umas 1,37 vezes), o que já era esperado: esses arquivos já estão comprimidos, quase não tem repetição, então cada código representa 1 ou 2 bytes e gasta de 9 a 16 bits. O arquivo aleatório de 20 MB enche e limpa o dicionário mais de 200 vezes, então serviu para testar bem o CLEAR.

Arquivos muito pequenos aumentam por causa do cabeçalho de 16 bytes e do EOF. Já o arquivo com o mesmo byte repetido é o melhor caso do LZW: cada nova sequência tem um byte a mais que a anterior, então 5 MB viraram pouco mais de 3 mil códigos.

Todos os testes, até os de 20 MB, rodaram em menos de 1 segundo, bem abaixo do limite de 60 s.

Também testamos os erros: sem parâmetros, modo inválido, `--debug` depois do modo, arquivo que não existe, descomprimir um arquivo que não é LZW, um arquivo vazio, um arquivo cortado, um arquivo com lixo depois do EOF e um arquivo corrompido. Em todos o programa mostrou a mensagem de erro e saiu com código diferente de zero.
