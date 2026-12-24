# Projetos de Estrutura de Dados em C

Cinco projetos da disciplina de Estrutura de Dados, com o professor Otávio Noura Teixeira. Cada pasta traz o código, o relatório em PDF, a saída dos testes e um README com as decisões de projeto.

| Projeto | Estruturas principais | Relatório | Vídeo |
|---|---|---|---|
| [1. Análise de algoritmos de busca](projeto1-busca) | Vetores dinâmicos, busca linear e binária | [PDF](projeto1-busca/relatorio.pdf) | _a adicionar_ |
| [2. Alocador de memória dinâmica](projeto2-alocador) | Lista encadeada implícita, aritmética de ponteiros | [PDF](projeto2-alocador/relatorio.pdf) | _a adicionar_ |
| [3. Simulador de cache LRU](projeto3-cache-lru) | Tabela hash e lista duplamente encadeada | [PDF](projeto3-cache-lru/relatorio.pdf) | _a adicionar_ |
| [4. Compressor de Huffman](projeto4-huffman) | Min-Heap, árvore binária, manipulação de bits | [PDF](projeto4-huffman/relatorio.pdf) | _a adicionar_ |
| [5. Roteador de pacotes](projeto5-roteador) | Grafo em listas de adjacência, Min-Heap, Dijkstra | [PDF](projeto5-roteador/relatorio.pdf) | _a adicionar_ |

**Alunos:** Toim Higor Oliveira de Sena (projetos 1 a 5) e Rafael Vicente Santos de Oliveira (projetos 2 a 5).

## Compilar

Basta um compilador C (GCC, Clang ou MinGW). Dentro da pasta de cada projeto:

```
gcc -std=c11 -O2 -Wall -Wextra -pedantic -o projeto_busca projeto_busca.c
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o alocador alocador_completo.c
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o lru lru_cache.c
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o huffman huffman.c -lm
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o roteador roteador.c -lm
```

Executado sem argumentos, cada programa roda os seus casos de teste.
