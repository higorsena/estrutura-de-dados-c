# Projeto 3 – Simulador de Cache LRU

**Vídeo:** _link a adicionar_ · **Relatório:** [relatorio.pdf](relatorio.pdf)

Cache de pares (chave, valor) com capacidade limitada. Quando enche, descarta o elemento menos recentemente usado (LRU). Usa **Tabela Hash + Lista Duplamente Encadeada** para que `lru_get` e `lru_put` sejam O(1).

Alunos: Toim Higor Oliveira de Sena e Rafael Vicente Santos de Oliveira. Professor: Otávio Noura Teixeira.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `lru_cache.c` | código completo em C (API, visualização, modo texto e testes) |
| `comandos_exemplo.txt` | Exemplo de entrada por comandos textuais |
| `relatorio.pdf` | relatório em formato de apresentação |
| `saida_testes.txt` | Saída de uma execução dos testes |

## Compilar e executar

```
gcc -std=c99 -O2 -Wall -Wextra -pedantic -o lru lru_cache.c
./lru                                  # casos de teste (20 verificações + desempenho)
./lru comandos_exemplo.txt     # comandos de um arquivo
./lru -                                # comandos digitados no teclado
```

Comandos: `CAP n`, `PUT k v`, `GET k`, `PRINT`, `FIM` (linhas com `#` são comentários).

## API

- `LRUCache* lru_create(int capacity)` – retorna `NULL` se a capacidade for ≤ 0.
- `int lru_get(LRUCache *cache, int key)` – valor ou `-1`; promove a chave para a cabeça.
- `void lru_put(LRUCache *cache, int key, int value)` – insere, atualiza ou faz a evicção da cauda.
- `void lru_free(LRUCache *cache)` – libera nós, baldes e a cache.
- `void lru_print_cache(const LRUCache *cache)` – desenha a lista (cabeça → cauda) e os baldes.

## Decisões de projeto

- Cada nó tem `prev`/`next` (lista de recência) e `prox_hash` (lista de colisão do balde).
- Número de baldes = menor primo ≥ capacidade, logo o fator de carga é ≤ 1.
- Dispersão `key mod num_baldes`, com cast para `unsigned` (aceita chaves negativas).
- Colisões por encadeamento.

## Casos de teste (20 OK, 0 falhas)

1. **Evicção:** capacidade 3, 4 inserções → a chave 1 (cauda) é removida. Também com N = 1000.
2. **Promotion:** A, B, C; `get(A)`; `put(D)` → B é removida.
3. **Atualização:** X = 10 e depois X = 20 → tamanho igual e `get(X) = 20`.
4. **Extras:** colisões, capacidade 1, chave negativa, cache vazia, capacidade 0 e teste de desempenho (≈ 39–80 ns por operação de 100 a 1 000 000 elementos).
