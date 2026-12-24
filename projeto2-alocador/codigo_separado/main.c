/*
 * main.c
 * Programa de testes do alocador: executa os 3 casos de teste obrigatorios
 * e uma demonstracao extra de tratamento de erros.
 */
#include <stdio.h>
#include "alocador.h"

static int total_ok = 0, total_falhas = 0;

static void verificar(int condicao, const char *descricao) {
    if (condicao) {
        printf("  [OK]     %s\n", descricao);
        total_ok++;
    } else {
        printf("  [FALHOU] %s\n", descricao);
        total_falhas++;
    }
}

/* ------------------------------------------------------------------ */
/* Caso 1: Esgotamento de memoria                                      */
/* ------------------------------------------------------------------ */
static void teste_esgotamento(void) {
    enum { MAX_PTRS = 64 };
    const size_t PEDIDO = 100 * 1024;   /* 100 KB por alocacao */
    void *ptrs[MAX_PTRS];
    int n = 0, i;
    void *p;

    printf("\n######## CASO 1: ESGOTAMENTO DE MEMORIA ########\n");
    heap_inicializar();

    /* Aloca sucessivamente ate o meu_malloc retornar NULL. */
    while (n < MAX_PTRS && (p = meu_malloc(PEDIDO)) != NULL) {
        printf("  meu_malloc(%lu) #%d -> %p\n", (unsigned long)PEDIDO, n + 1, p);
        ptrs[n++] = p;
    }
    printf("  meu_malloc(%lu) #%d -> NULL (sem espaco continuo suficiente)\n",
           (unsigned long)PEDIDO, n + 1);

    heap_dump();

    verificar(n > 0, "conseguiu alocar ao menos um bloco antes de esgotar");
    verificar(meu_malloc(PEDIDO) == NULL, "nova alocacao de 100 KB retorna NULL");
    verificar(heap_maior_livre() < PEDIDO, "maior bloco livre e menor que o pedido");
    verificar(meu_malloc(TAMANHO_HEAP * 2) == NULL, "pedido maior que o heap inteiro retorna NULL");

    /* Uma alocacao pequena ainda cabe na sobra do final. */
    p = meu_malloc(1024);
    verificar(p != NULL, "alocacao pequena (1 KB) ainda cabe na sobra final");
    meu_free(p);

    /* Libera tudo: com a coalescencia o heap deve voltar a ser 1 bloco livre. */
    for (i = 0; i < n; i++)
        meu_free(ptrs[i]);
    heap_dump();
    verificar(heap_num_blocos() == 1 && heap_num_blocos_livres() == 1,
              "apos liberar tudo, o heap volta a ser um unico bloco livre");
}

/* ------------------------------------------------------------------ */
/* Caso 2: Fragmentacao e reaproveitamento                             */
/* ------------------------------------------------------------------ */
static void teste_reaproveitamento(void) {
    void *A, *B, *C, *D;

    printf("\n######## CASO 2: FRAGMENTACAO E REAPROVEITAMENTO ########\n");
    heap_inicializar();

    A = meu_malloc(100);
    B = meu_malloc(200);
    C = meu_malloc(300);
    printf("  A = meu_malloc(100) -> %p\n", A);
    printf("  B = meu_malloc(200) -> %p\n", B);
    printf("  C = meu_malloc(300) -> %p\n", C);
    heap_dump();

    printf("  meu_free(B)\n");
    meu_free(B);
    heap_dump();
    verificar(heap_num_blocos_livres() == 2, "liberar B cria um 'buraco' (2 blocos livres: B e o final)");

    D = meu_malloc(150);   /* tamanho <= B */
    printf("  D = meu_malloc(150) -> %p\n", D);
    heap_dump();

    verificar(D == B, "D reutilizou exatamente o endereco de B (First-Fit)");
    verificar(D != NULL && (char *)D < (char *)C, "D ficou antes de C, e nao no final do heap");

    meu_free(A);
    meu_free(C);
    meu_free(D);
}

/* ------------------------------------------------------------------ */
/* Caso 3: Coalescencia completa                                       */
/* ------------------------------------------------------------------ */
static void teste_coalescencia(void) {
    void *A, *B, *C, *E;
    size_t tamA, tamB;

    printf("\n######## CASO 3: COALESCENCIA COMPLETA ########\n");
    heap_inicializar();

    A = meu_malloc(128);
    B = meu_malloc(256);
    C = meu_malloc(512);
    tamA = heap_tamanho_bloco(A);
    tamB = heap_tamanho_bloco(B);
    printf("  A = meu_malloc(128) -> %p\n", A);
    printf("  B = meu_malloc(256) -> %p\n", B);
    printf("  C = meu_malloc(512) -> %p\n", C);
    heap_dump();

    printf("  meu_free(A)\n");
    meu_free(A);
    printf("  meu_free(B)   (B e vizinho de A, que esta livre -> fusao)\n");
    meu_free(B);
    heap_dump();

    verificar(heap_num_blocos() == 3,
              "heap tem 3 blocos: [A+B livre] [C ocupado] [resto livre]");
    verificar(heap_tamanho_bloco(A) > tamA + tamB,
              "bloco em A cresceu: tamanho = A + cabecalho de B + B");
    printf("           (tamanho A = %lu, B = %lu, bloco fundido = %lu)\n",
           (unsigned long)tamA, (unsigned long)tamB,
           (unsigned long)heap_tamanho_bloco(A));

    /* Prova pratica: um pedido maior que A e maior que B isoladamente,
     * mas que cabe em A+B, deve ser atendido no endereco de A. */
    E = meu_malloc(tamA + tamB);
    printf("  E = meu_malloc(%lu) -> %p\n", (unsigned long)(tamA + tamB), E);
    verificar(E == A, "E (maior que A e que B sozinhos) coube no bloco fundido A+B");
    meu_free(E);

    /* Liberando C: funde com o anterior (A+B) e com o proximo (resto). */
    printf("  meu_free(C)   (funde com o anterior E com o proximo)\n");
    meu_free(C);
    heap_dump();
    verificar(heap_num_blocos() == 1,
              "apos liberar C o heap volta a ser um unico bloco livre");
}

/* ------------------------------------------------------------------ */
/* Extra: robustez do meu_free                                         */
/* ------------------------------------------------------------------ */
static void teste_erros(void) {
    void *A, *B;
    int x;

    printf("\n######## EXTRA: TRATAMENTO DE ERROS NO meu_free ########\n");
    heap_inicializar();

    A = meu_malloc(64);
    B = meu_malloc(64);

    meu_free(NULL);                    /* nao faz nada */
    meu_free(&x);                      /* ponteiro fora do heap */
    meu_free((char *)A + 8);           /* ponteiro no meio de um bloco */
    meu_free(A);
    meu_free(A);                       /* liberacao dupla */

    verificar(heap_num_blocos_livres() == 2 && heap_num_blocos() == 3,
              "ponteiros invalidos e double free nao corromperam o heap");
    verificar(meu_malloc(0) == NULL, "meu_malloc(0) retorna NULL");

    meu_free(B);
    verificar(heap_num_blocos() == 1, "heap volta a ser um unico bloco livre");
}

int main(void) {
    teste_esgotamento();
    teste_reaproveitamento();
    teste_coalescencia();
    teste_erros();

    printf("\n================ RESULTADO: %d OK, %d FALHA(S) ================\n",
           total_ok, total_falhas);
    return total_falhas == 0 ? 0 : 1;
}
