# Projeto 2 – Alocador de Memória Dinâmica Simplificado

**Vídeo:** _link a adicionar_ · **Relatório:** [relatorio.pdf](relatorio.pdf)

Alunos: Toim Higor Oliveira de Sena e Rafael Vicente Santos de Oliveira. Professor: Otávio Noura Teixeira.

Mini-biblioteca em C que simula um heap: um vetor contínuo de 1 MB (`1024 * 1024` bytes) gerenciado pelas funções `meu_malloc`, `meu_free` e `heap_dump`.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `alocador_completo.c` | interface, implementação e testes num único `.c` |
| `relatorio.pdf` | relatório em formato de apresentação |
| `codigo_separado/alocador.h` | Interface (API) da biblioteca |
| `codigo_separado/alocador.c` | Implementação: cabeçalho de bloco, First-Fit, divisão, coalescência e `heap_dump` |
| `codigo_separado/main.c` | Os 3 casos de teste obrigatórios e um teste extra de tratamento de erros |
| `saida_testes.txt` | Saída de uma execução dos testes |

## Como compilar e executar

```
gcc -std=c99 -Wall -Wextra -pedantic -o alocador.exe alocador_completo.c
./alocador.exe
```

## Decisões de projeto

**Cabeçalho do bloco (Cap. 9).** Cada bloco começa com
```c
typedef struct cabecalho {
    size_t tamanho;  /* bytes da área de dados */
    int    livre;    /* 1 = Livre, 0 = Ocupado */
} Cabecalho;
```
Logo depois do cabeçalho vem a área de dados, cujo endereço é o que `meu_malloc` devolve.

**Lista encadeada implícita (Cap. 4 e 6).** O cabeçalho não guarda um ponteiro `proximo`. O próximo bloco é obtido com aritmética de ponteiros:
`proximo = (Cabecalho *)((unsigned char *)b + TAM_CAB + b->tamanho)`.

**Alinhamento.** Os tamanhos pedidos são arredondados para múltiplos de 8 bytes, e o cabeçalho também é alinhado. Assim todo ponteiro devolvido fica alinhado.

**`meu_malloc` (First-Fit + divisão).** A função percorre a lista desde o início e usa o primeiro bloco livre com `tamanho >= pedido`. Se a sobra comporta um novo cabeçalho mais 8 bytes de dados, o bloco é dividido e a sobra vira um novo bloco livre. Se não houver bloco adequado, a função retorna `NULL`.

**`meu_free` (coalescência automática).** A função percorre a lista e localiza o bloco, guardando também o bloco anterior. Depois marca o bloco como livre e:
1. funde com o **próximo** bloco, se ele estiver livre;
2. funde com o **anterior**, se ele estiver livre.

A função também ignora, com uma mensagem de aviso, `NULL`, ponteiros fora do heap, ponteiros que não estão no início de um bloco e liberação dupla.

**`heap_dump`.** Mostra para cada bloco o endereço, o offset, o tamanho e o estado (Ocupado/Livre). Também desenha um mapa `[CAB][DADOS]` dos blocos e mostra estatísticas: total livre e ocupado, maior bloco livre e fragmentação externa (`1 - maior_livre / total_livre`).

## Casos de teste (todos passam: 16 OK, 0 falhas)

1. **Esgotamento de memória:** são feitas alocações sucessivas de 100 KB até o retorno ser `NULL`. Depois tudo é liberado e o heap volta a ser um único bloco.
2. **Fragmentação e reaproveitamento:** aloca A, B e C, libera B e aloca D (150 B, menor ou igual a B). O teste verifica que `D == B` e que a sobra virou um bloco livre.
3. **Coalescência completa:** aloca A, B e C, libera A e B e verifica que se fundiram num único bloco livre (128 + 8 + 256 = 392 B). Um pedido de 384 B, que não caberia em A nem em B sozinhos, é atendido no endereço de A. Ao liberar C, o bloco funde com os dois vizinhos e o heap volta a ser um único bloco.
4. **Extra:** `meu_free` com ponteiro inválido e com liberação dupla não corrompe o heap, e `meu_malloc(0)` retorna `NULL`.

> Observação: como a lista é implícita (só anda para frente), a fusão com o bloco anterior exige percorrer a lista desde o início, o que custa O(n). Uma melhoria possível seria usar *boundary tags* (um rodapé com o tamanho no fim de cada bloco) para fazer essa fusão em O(1).
