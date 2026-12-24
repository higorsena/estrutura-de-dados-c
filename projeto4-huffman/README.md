# Projeto 4 – Compressor e Descompressor de Arquivos (Huffman)

**Vídeo:** _link a adicionar_ · **Relatório:** [relatorio.pdf](relatorio.pdf)

Compressão sem perdas de arquivos de qualquer tipo (texto ou binário) com o algoritmo de Huffman: bytes mais frequentes recebem códigos de bits mais curtos.

Alunos: Toim Higor Oliveira de Sena e Rafael Vicente Santos de Oliveira. Professor: Otávio Noura Teixeira.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `huffman.c` | código completo em C (compressão, descompressão, visualização e testes) |
| `relatorio.pdf` | relatório em formato de apresentação |
| `saida_testes.txt` | Saída de uma execução dos testes (35 OK, 0 falhas) |

## Compilar e executar

```
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o huffman huffman.c -lm
./huffman                          # casos de teste
./huffman c entrada saida.huff     # comprime (mostra árvore, códigos e relatório)
./huffman d saida.huff restaurado  # descomprime
./huffman c entrada saida.huff -v  # idem, com a árvore inteira
```

Para conferir a integridade no Windows: `fc /b original restaurado` (no Linux: `cmp` ou `diff`).

## Estruturas de dados

1. **Tabela de frequência:** `unsigned long freq[256]`.
2. **Min-Heap de árvores:** vetor de `No*`; filhos de `i` em `2i+1` e `2i+2`. Prioridade: menor frequência; empate decidido por um número de ordem fixo, para que o compressor e o descompressor montem exatamente a mesma árvore.
3. **Árvore de Huffman:** `No { byte, freq, ordem, esq, dir }`; esquerda = bit 0, direita = bit 1.
4. **Tabela de códigos:** cadeias de `'0'`/`'1'` (uma por byte).
5. **Escrita/leitura bit a bit:** buffer de 1 byte manipulado com `<<`, `>>`, `&` e `|`.

## Formato do arquivo `.huff`

| Campo | Tamanho |
|---|---|
| Assinatura `HUFF` | 4 bytes |
| Tamanho original | 4 bytes |
| Quantidade K de símbolos distintos | 2 bytes |
| Tabela de frequências (símbolo + frequência) | K × 5 bytes |
| Dados compactados (último byte completado com zeros) | restante |

## Casos de teste (35 OK, 0 falhas)

| Caso | Original | Comprimido | Taxa |
|---|---|---|---|
| Exemplo didático `ABRACADABRA` | 11 B | 38 B | 345 % (cabeçalho domina) |
| 1. Símbolo único (10 000 × `A`) | 10 000 B | 1 265 B | 12,65 % |
| 2a. Executável (varia a cada compilação) | 107 629 B | 83 281 B | 77,38 % |
| 2b. Imagem BMP 128×128 | 49 206 B | 16 207 B | 32,94 % |
| 2c. Bytes aleatórios (pior caso) | 50 000 B | 51 290 B | 102,58 % |
| 3. Arquivo vazio | 0 B | 10 B | indefinida |
| Extra: texto | 61 800 B | 32 138 B | 52,00 % |

Em todos os casos o arquivo restaurado é idêntico ao original (0 bytes diferentes). Também são testados: arquivo inexistente, arquivo sem a assinatura `HUFF` e arquivo `.huff` truncado.

Casos especiais tratados:
- **Símbolo único:** a raiz da árvore já é folha (código de tamanho 0). Por convenção o símbolo recebe o código `"0"`, ou seja, 1 bit por byte.
- **Arquivo vazio:** o `.huff` tem só o cabeçalho mínimo (10 bytes, K = 0) e a descompressão gera um arquivo de 0 bytes.
- **Fim dos dados:** o descompressor para depois de gerar exatamente o tamanho original, então os bits de preenchimento do último byte são ignorados.
