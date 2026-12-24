# Projeto 1 — Análise Empírica e Comparativa de Algoritmos de Busca

**Vídeo:** _link a adicionar_ · **Relatório:** [relatorio.pdf](relatorio.pdf)

Aluno: Toim Higor Oliveira de Sena. Professor: Otávio Noura Teixeira.

## Objetivo

Comparar busca linear O(N) e busca binária O(log N) em vetores dinâmicos, a partir de arquivos de texto gerados automaticamente, contabilizando comparações e tempo de CPU.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `projeto_busca.c` | código completo em C |
| `relatorio.pdf` | relatório em formato de apresentação |
| `resultados_exemplo.csv` | Resultados medidos (Windows 11, MinGW GCC 6.3.0, -O2) |
| `saida_testes.txt` | Tabela impressa pelo programa nessa execução |

## Requisitos

- Compilador de C compatível com C11 (GCC, Clang ou MinGW).
- Não requer bibliotecas externas.
- Os formatos usam `%lu` com cast (e não `%zu`), para compilar sem avisos também no MinGW antigo do Windows.

## Compilação

No Linux/macOS:

```bash
gcc -std=c11 -O2 -Wall -Wextra -pedantic projeto_busca.c -o projeto_busca
./projeto_busca
```

No Windows (PowerShell com MinGW no PATH):

```powershell
gcc -std=c11 -O2 -Wall -Wextra -pedantic projeto_busca.c -o projeto_busca.exe
.\projeto_busca.exe
```

O programa cria a pasta `dados/` (cerca de 40 MB de arquivos de teste) e o arquivo `resultados.csv` no diretório em que for executado.

## Como funciona

1. Para cada tamanho N=1.000, 10.000, 100.000 e 1.000.000, gera arquivos de entrada com os cenários Ausente, Início, Meio e Fim.
2. O arquivo começa com `N chave`, seguido por um inteiro por linha.
3. Lê os números para um vetor alocado dinamicamente com `malloc`.
4. Copia o vetor e ordena a cópia com `qsort` para a busca binária.
5. Valida se os algoritmos encontram ou não encontram a chave conforme o cenário.
6. Executa cada busca 1.000 vezes no mínimo, aumentando a contagem em potências de 10, até ter ao menos 20 ms de tempo de CPU (limite: 1.000.000 repetições). Assim evita arredondamentos a zero em buscas muito rápidas.
7. Exibe uma tabela e grava `resultados.csv` para gráficos/relatório.

## Como ler os resultados

- `Linear(us)` e `Binaria(us)`: tempo médio de CPU por busca, em microssegundos.
- `Comp(L)` e `Comp(B)`: média de comparações entre a chave e um elemento da lista.
- `Reps(L)` e `Reps(B)`: número real de execuções usado no cálculo da média.

As buscas são medidas sem incluir leitura ou ordenação. Essa separação permite comparar os custos da operação de busca isoladamente. No uso real, ordenar previamente custa tempo adicional de ordem O(N log N) e pode não compensar para uma única consulta.

## Resultados esperados (teóricos)

- Busca linear, chave ausente: exatamente N comparações.
- Busca linear, chave no início: exatamente 1 comparação.
- Busca linear, chave no meio: aproximadamente N/2 comparações.
- Busca linear, chave no fim: exatamente N comparações.
- Busca binária: aproximadamente log2(N) comparações, independentemente da posição original da chave no arquivo. O algoritmo recebe o vetor ordenado.

## Arquivos criados

- `dados/dados_<N>_<Cenario>.txt`: massas de teste.
- `resultados.csv`: métricas medidas.

## Organizacao do codigo

- `gerar_arquivo` e `ler_arquivo`: criacao e leitura dos arquivos de teste.
- `busca_linear` e `busca_binaria`: implementacoes dos algoritmos e contagem de comparacoes.
- `medir_busca`: repeticoes e medicao do tempo de CPU de cada busca.
- `executar_teste`: prepara o vetor original e a copia ordenada, valida as respostas e registra as metricas.
- `main`: define tamanhos e cenarios e coordena os testes.

