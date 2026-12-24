# Projeto 5 – Roteador de Pacotes e Topologia de Rede

**Vídeo:** _link a adicionar_ · **Relatório:** [relatorio.pdf](relatorio.pdf)

Lê uma rede de um arquivo de texto e calcula a rota de menor latência entre dois roteadores com o Algoritmo de Dijkstra.

Alunos: Toim Higor Oliveira de Sena e Rafael Vicente Santos de Oliveira. Professor: Otávio Noura Teixeira.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `roteador.c` | Código completo em C (grafo, Min-Heap, Dijkstra, visualização e testes) |
| `topologia_caso1.txt`, `2`, `3` | Uma rede de exemplo para cada caso de teste obrigatório |
| `relatorio.pdf` | Relatório em formato de apresentação |
| `saida_testes.txt` | Saída de uma execução dos testes (23 OK, 0 falhas) |

## Compilar e executar

```
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o roteador roteador.c -lm
./roteador                             # casos de teste
./roteador topologia_caso1.txt         # desenha a rede e pergunta origem e destino
./roteador topologia_caso1.txt R1 R2   # rota direta pela linha de comando
./roteador topologia_caso1.txt R1 R2 -v   # com o passo a passo do Dijkstra
```

## Formato da topologia

Primeira linha: `vertices arestas`. Depois, uma linha `origem destino custo` por conexão. Roteadores de 1 a V (`3` ou `R3`), conexões nos dois sentidos, custo >= 0. `#` inicia comentário.
