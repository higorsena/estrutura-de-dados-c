/*
 * ============================================================================
 *  PROJETO 3 - Simulador de Cache LRU (Least Recently Used)
 *  Cache de alta performance com Tabela Hash + Lista Duplamente Encadeada
 *
 *  Compilar:  gcc -std=c99 -O2 -Wall -Wextra -pedantic -o lru lru_cache.c
 *  Executar:
 *     ./lru                      -> roda os casos de teste obrigatorios
 *     ./lru comandos.txt         -> executa comandos textuais de um arquivo
 *     ./lru -                    -> le comandos textuais do teclado (stdin)
 *
 *  Comandos textuais (um por linha):
 *     CAP n       cria (ou recria) a cache com capacidade n
 *     PUT k v     insere/atualiza a chave k com o valor v
 *     GET k       busca a chave k (imprime -1 se nao encontrada)
 *     PRINT       desenha a lista e a tabela hash
 *     FIM         encerra
 *     # ...       comentario
 * ============================================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------------ */
/* Tipos estruturados (Cap. 9)                                              */
/* ------------------------------------------------------------------------ */

/* No da cache. Participa de DUAS estruturas ao mesmo tempo:
 *  - da lista duplamente encadeada de recencia (prev / next);
 *  - da lista de colisao do seu balde na tabela hash (prox_hash). */
typedef struct no {
    int key;
    int value;
    struct no *prev;       /* vizinho mais recente  (em direcao a cabeca) */
    struct no *next;       /* vizinho menos recente (em direcao a cauda)  */
    struct no *prox_hash;  /* proximo no do mesmo balde (encadeamento)    */
} No;

typedef struct {
    int capacity;          /* numero maximo de elementos                  */
    int size;              /* numero atual de elementos                   */
    No *head;              /* mais recentemente usado                     */
    No *tail;              /* menos recentemente usado (alvo da evicao)   */
    No **baldes;           /* vetor de baldes da tabela hash              */
    int num_baldes;
    int verbose;           /* 1 = imprime mensagens de cada operacao      */
} LRUCache;

/* ------------------------------------------------------------------------ */
/* Tabela hash (Cap. 19)                                                    */
/* ------------------------------------------------------------------------ */

static int eh_primo(int n) {
    int d;
    if (n < 2) return 0;
    for (d = 2; (long)d * d <= n; d++)
        if (n % d == 0) return 0;
    return 1;
}

/* Numero de baldes: o menor primo >= capacidade. Com fator de carga <= 1
 * cada balde tem, em media, no maximo 1 elemento -> busca O(1). */
static int escolher_num_baldes(int capacity) {
    int n = capacity < 2 ? 2 : capacity;
    while (!eh_primo(n)) n++;
    return n;
}

/* Funcao de dispersao: resto da divisao (chaves negativas tratadas). */
static int hash(const LRUCache *c, int key) {
    return (int)((unsigned int)key % (unsigned int)c->num_baldes);
}

static No *hash_buscar(const LRUCache *c, int key) {
    No *p;
    for (p = c->baldes[hash(c, key)]; p != NULL; p = p->prox_hash)
        if (p->key == key)
            return p;
    return NULL;
}

static void hash_inserir(LRUCache *c, No *n) {
    int h = hash(c, n->key);
    n->prox_hash = c->baldes[h];   /* insere no inicio do balde */
    c->baldes[h] = n;
}

static void hash_remover(LRUCache *c, No *n) {
    No **pp = &c->baldes[hash(c, n->key)];
    while (*pp != NULL && *pp != n)
        pp = &(*pp)->prox_hash;
    if (*pp == n)
        *pp = n->prox_hash;
}

/* ------------------------------------------------------------------------ */
/* Lista duplamente encadeada (Cap. 4 e 14) - todas as operacoes O(1)       */
/* ------------------------------------------------------------------------ */

/* Desliga o no da lista, religando seus vizinhos entre si. */
static void lista_desligar(LRUCache *c, No *n) {
    if (n->prev != NULL) n->prev->next = n->next;
    else                 c->head = n->next;      /* era a cabeca */
    if (n->next != NULL) n->next->prev = n->prev;
    else                 c->tail = n->prev;      /* era a cauda  */
    n->prev = n->next = NULL;
}

/* Insere o no na cabeca (posicao de mais recente). */
static void lista_inserir_cabeca(LRUCache *c, No *n) {
    n->prev = NULL;
    n->next = c->head;
    if (c->head != NULL) c->head->prev = n;
    c->head = n;
    if (c->tail == NULL) c->tail = n;            /* lista estava vazia */
}

/* Promove um no ja existente para a cabeca. */
static void lista_mover_cabeca(LRUCache *c, No *n) {
    if (c->head == n) return;
    lista_desligar(c, n);
    lista_inserir_cabeca(c, n);
}

/* ------------------------------------------------------------------------ */
/* API da cache                                                             */
/* ------------------------------------------------------------------------ */

LRUCache *lru_create(int capacity) {
    LRUCache *c;
    if (capacity <= 0) {
        printf("  [erro] lru_create(%d): a capacidade deve ser positiva.\n", capacity);
        return NULL;
    }
    c = (LRUCache *)malloc(sizeof(LRUCache));
    if (c == NULL) {
        printf("  [erro] lru_create: memoria insuficiente.\n");
        return NULL;
    }
    c->capacity = capacity;
    c->size = 0;
    c->head = c->tail = NULL;
    c->num_baldes = escolher_num_baldes(capacity);
    c->baldes = (No **)calloc((size_t)c->num_baldes, sizeof(No *));
    c->verbose = 1;
    if (c->baldes == NULL) {
        printf("  [erro] lru_create: memoria insuficiente para a tabela.\n");
        free(c);
        return NULL;
    }
    return c;
}

int lru_get(LRUCache *cache, int key) {
    No *n;
    if (cache == NULL) return -1;
    n = hash_buscar(cache, key);                 /* O(1) em media */
    if (n == NULL) {
        if (cache->verbose)
            printf("  get(%d) = -1  (nao encontrada)\n", key);
        return -1;
    }
    lista_mover_cabeca(cache, n);                /* O(1): vira o mais recente */
    if (cache->verbose)
        printf("  get(%d) = %d  (promovida para a cabeca)\n", key, n->value);
    return n->value;
}

void lru_put(LRUCache *cache, int key, int value) {
    No *n;
    if (cache == NULL) return;

    n = hash_buscar(cache, key);
    if (n != NULL) {                             /* chave existente: atualiza */
        int antigo = n->value;
        n->value = value;
        lista_mover_cabeca(cache, n);
        if (cache->verbose)
            printf("  put(%d, %d): valor atualizado (%d -> %d), promovida\n",
                   key, value, antigo, value);
        return;
    }

    if (cache->size == cache->capacity) {        /* cheia: remove a cauda (LRU) */
        No *lru = cache->tail;
        if (cache->verbose)
            printf("  put(%d, %d): cache cheia -> EVICCAO da chave %d (valor %d)\n",
                   key, value, lru->key, lru->value);
        lista_desligar(cache, lru);
        hash_remover(cache, lru);
        free(lru);
        cache->size--;
    } else if (cache->verbose) {
        printf("  put(%d, %d): inserida\n", key, value);
    }

    n = (No *)malloc(sizeof(No));
    if (n == NULL) {
        printf("  [erro] lru_put: memoria insuficiente.\n");
        return;
    }
    n->key = key;
    n->value = value;
    n->prox_hash = NULL;
    lista_inserir_cabeca(cache, n);
    hash_inserir(cache, n);
    cache->size++;
}

void lru_free(LRUCache *cache) {
    No *p, *prox;
    if (cache == NULL) return;
    for (p = cache->head; p != NULL; p = prox) {
        prox = p->next;
        free(p);
    }
    free(cache->baldes);
    free(cache);
}

/* ------------------------------------------------------------------------ */
/* Visualizacao                                                             */
/* ------------------------------------------------------------------------ */

void lru_print_cache(const LRUCache *cache) {
    const No *p;
    int i;
    if (cache == NULL) {
        printf("  (cache inexistente)\n");
        return;
    }

    printf("\n  +------------------------- CACHE LRU -------------------------+\n");
    printf("  | Tamanho: %d/%d   Baldes da tabela hash: %d\n",
           cache->size, cache->capacity, cache->num_baldes);

    printf("  | Lista (cabeca = mais recente -> cauda = menos recente):\n  | HEAD");
    if (cache->head == NULL)
        printf(" -> (vazia)");
    for (p = cache->head; p != NULL; p = p->next)
        printf(" %s [%d:%d]", p == cache->head ? "->" : "<->", p->key, p->value);
    printf(" <- TAIL\n");

    printf("  | Tabela hash (balde -> nos encadeados):\n");
    for (i = 0; i < cache->num_baldes; i++) {
        printf("  |   [%2d]", i);
        for (p = cache->baldes[i]; p != NULL; p = p->prox_hash)
            printf(" -> (%d:%d)", p->key, p->value);
        printf(" -> NULL\n");
    }
    printf("  +-------------------------------------------------------------+\n\n");
}

/* ------------------------------------------------------------------------ */
/* Modo de comandos textuais                                                */
/* ------------------------------------------------------------------------ */

static int executar_comandos(FILE *entrada) {
    char linha[256], cmd[16];
    int a, b, lidos;
    LRUCache *cache = NULL;

    while (fgets(linha, sizeof(linha), entrada) != NULL) {
        if (linha[0] == '#' || linha[0] == '\n' || linha[0] == '\r')
            continue;
        lidos = sscanf(linha, "%15s %d %d", cmd, &a, &b);
        if (lidos < 1) continue;

        printf("> %s", linha);
        if (strchr(linha, '\n') == NULL) printf("\n");

        if (strcmp(cmd, "CAP") == 0 && lidos == 2) {
            lru_free(cache);
            cache = lru_create(a);
            if (cache) printf("  cache criada com capacidade %d\n", a);
        } else if (strcmp(cmd, "FIM") == 0) {
            break;
        } else if (cache == NULL) {
            printf("  [erro] crie a cache primeiro com: CAP n\n");
        } else if (strcmp(cmd, "PUT") == 0 && lidos == 3) {
            lru_put(cache, a, b);
        } else if (strcmp(cmd, "GET") == 0 && lidos == 2) {
            lru_get(cache, a);
        } else if (strcmp(cmd, "PRINT") == 0) {
            lru_print_cache(cache);
        } else {
            printf("  [erro] comando invalido. Use CAP n, PUT k v, GET k, PRINT ou FIM\n");
        }
    }
    lru_free(cache);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Casos de teste                                                           */
/* ------------------------------------------------------------------------ */

static int total_ok = 0, total_falhas = 0;

static void verificar(int condicao, const char *descricao) {
    if (condicao) { printf("  [OK]     %s\n", descricao); total_ok++; }
    else          { printf("  [FALHOU] %s\n", descricao); total_falhas++; }
}

/* Chaves com nomes, como no enunciado. */
enum { A = 1, B = 2, C = 3, D = 4, X = 24 };

static void teste_eviccao(void) {
    LRUCache *c;
    int i, ok;

    printf("\n######## CASO 1: ESTOURO DE CAPACIDADE (EVICCAO) ########\n");
    printf("  Capacidade N = 3; inserindo N + 1 = 4 elementos (chaves 1, 2, 3, 4)\n");
    c = lru_create(3);
    lru_put(c, 1, 100);
    lru_put(c, 2, 200);
    lru_put(c, 3, 300);
    lru_print_cache(c);
    lru_put(c, 4, 400);   /* cheia: a chave 1 (cauda) deve sair */
    lru_print_cache(c);

    verificar(c->size == 3, "o tamanho continua igual a capacidade (3)");
    verificar(c->tail->key == 2, "a nova cauda e a chave 2");
    verificar(c->head->key == 4, "a cabeca e a chave 4, recem inserida");
    verificar(lru_get(c, 1) == -1, "a chave 1 (antiga cauda) foi removida: get(1) = -1");
    verificar(lru_get(c, 2) == 200 && lru_get(c, 3) == 300 && lru_get(c, 4) == 400,
              "as chaves 2, 3 e 4 continuam na cache");
    lru_free(c);

    /* Mesmo teste com N = 1000, sem imprimir cada operacao. */
    c = lru_create(1000);
    c->verbose = 0;
    for (i = 0; i <= 1000; i++)          /* N + 1 insercoes: chaves 0..1000 */
        lru_put(c, i, i * 10);
    ok = (lru_get(c, 0) == -1);
    for (i = 1; i <= 1000 && ok; i++)
        ok = (lru_get(c, i) == i * 10);
    verificar(ok && c->size == 1000,
              "com N = 1000: so a chave 0 (a menos recente) foi removida");
    lru_free(c);
}

static void teste_promocao(void) {
    LRUCache *c;

    printf("\n######## CASO 2: ATUALIZACAO DE RECENCIA (PROMOTION) ########\n");
    printf("  Chaves: A = 1, B = 2, C = 3, D = 4. Capacidade 3.\n");
    c = lru_create(3);
    lru_put(c, A, 10);
    lru_put(c, B, 20);
    lru_put(c, C, 30);
    lru_print_cache(c);

    printf("  Acessando A via get:\n");
    lru_get(c, A);
    lru_print_cache(c);
    verificar(c->head->key == A, "A foi promovida para a cabeca");
    verificar(c->tail->key == B, "B passou a ser a cauda (menos recente)");

    printf("  Inserindo D:\n");
    lru_put(c, D, 40);
    lru_print_cache(c);

    verificar(lru_get(c, B) == -1, "B foi o alvo da eviccao: get(B) = -1");
    verificar(lru_get(c, A) == 10, "A continua na cache, pois tinha sido promovida");
    verificar(lru_get(c, C) == 30 && lru_get(c, D) == 40, "C e D continuam na cache");
    lru_free(c);
}

static void teste_atualizacao(void) {
    LRUCache *c;
    int tamanho_antes;

    printf("\n######## CASO 3: ATUALIZACAO DE VALOR ########\n");
    printf("  Chave X = 24. Capacidade 3.\n");
    c = lru_create(3);
    lru_put(c, A, 10);
    lru_put(c, X, 10);
    tamanho_antes = c->size;
    lru_print_cache(c);

    lru_put(c, X, 20);
    lru_print_cache(c);

    verificar(c->size == tamanho_antes, "o tamanho da cache nao mudou (continua 2)");
    verificar(lru_get(c, X) == 20, "get(X) retorna 20");
    verificar(hash_buscar(c, X) != NULL && hash_buscar(c, X)->prox_hash == NULL &&
              c->baldes[hash(c, X)] == hash_buscar(c, X),
              "existe um unico no para X na tabela hash (sem duplicata)");
    lru_free(c);
}

static void teste_extras(void) {
    LRUCache *c;

    printf("\n######## EXTRA: COLISOES, CAPACIDADE 1 E ERROS ########\n");
    c = lru_create(3);                   /* 3 baldes: 1, 4 e 7 caem no balde 1 */
    lru_put(c, 1, 11);
    lru_put(c, 4, 44);
    lru_put(c, 7, 77);
    lru_print_cache(c);
    verificar(lru_get(c, 1) == 11 && lru_get(c, 4) == 44 && lru_get(c, 7) == 77,
              "chaves que colidem no mesmo balde sao encontradas corretamente");
    lru_put(c, 10, 100);                 /* remove a LRU (chave 1), que divide o balde com 4 e 7 */
    lru_print_cache(c);
    verificar(lru_get(c, 1) == -1 && lru_get(c, 7) == 77,
              "a eviccao removeu o no certo da lista de colisao");
    lru_free(c);

    c = lru_create(1);
    lru_put(c, 5, 50);
    lru_put(c, 6, 60);
    verificar(lru_get(c, 5) == -1 && lru_get(c, 6) == 60 && c->head == c->tail,
              "capacidade 1: cada insercao nova substitui a anterior");
    lru_free(c);

    c = lru_create(2);
    verificar(lru_get(c, 99) == -1, "get em cache vazia retorna -1");
    lru_put(c, -5, 1);
    verificar(lru_get(c, -5) == 1, "chaves negativas funcionam");
    lru_free(c);

    verificar(lru_create(0) == NULL, "lru_create(0) e recusada (retorna NULL)");
}

/* Gera inteiros espalhados mesmo no Windows (RAND_MAX = 32767). */
static int aleatorio(int limite) {
    unsigned long long v = (unsigned long long)rand() * ((unsigned long long)RAND_MAX + 1ULL)
                         + (unsigned long long)rand();
    return (int)(v % (unsigned long long)limite);
}

static void teste_desempenho(void) {
    const int capacidades[] = {100, 10000, 1000000};
    const long OPERACOES = 2000000L;
    int t;

    printf("\n######## EXTRA: DESEMPENHO O(1) ########\n");
    printf("  %d milhoes de operacoes (metade get, metade put), chaves aleatorias\n",
           (int)(OPERACOES / 1000000L));
    printf("  %12s | %14s | %10s\n", "Capacidade", "ns por operacao", "Acertos");
    printf("  -------------+----------------+-----------\n");

    srand(42);
    for (t = 0; t < 3; t++) {
        int cap = capacidades[t];
        long i, acertos = 0;
        clock_t ini, fim;
        LRUCache *c = lru_create(cap);
        c->verbose = 0;
        for (i = 0; i < cap; i++)                 /* enche a cache antes de medir */
            lru_put(c, (int)i, (int)i);

        ini = clock();
        for (i = 0; i < OPERACOES; i++) {
            int k = aleatorio(2 * cap);           /* ~50% de chance de acerto */
            if (i % 2 == 0) {
                if (lru_get(c, k) != -1) acertos++;
            } else {
                lru_put(c, k, (int)i);
            }
        }
        fim = clock();

        printf("  %12d | %14.1f | %9.1f%%\n", cap,
               (double)(fim - ini) * 1e9 / CLOCKS_PER_SEC / OPERACOES,
               100.0 * acertos / (OPERACOES / 2));
        lru_free(c);
    }
    printf("  O custo por operacao fica na mesma ordem de grandeza para qualquer\n");
    printf("  capacidade: get e put nao dependem do numero de elementos.\n");
}

int main(int argc, char *argv[]) {
    if (argc > 1) {
        FILE *f = strcmp(argv[1], "-") == 0 ? stdin : fopen(argv[1], "r");
        if (f == NULL) {
            printf("Nao foi possivel abrir %s\n", argv[1]);
            return 1;
        }
        executar_comandos(f);
        if (f != stdin) fclose(f);
        return 0;
    }

    teste_eviccao();
    teste_promocao();
    teste_atualizacao();
    teste_extras();
    teste_desempenho();

    printf("\n================ RESULTADO: %d OK, %d FALHA(S) ================\n",
           total_ok, total_falhas);
    return total_falhas == 0 ? 0 : 1;
}
