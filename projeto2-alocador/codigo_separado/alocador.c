/*
 * alocador.c
 * Implementacao de um alocador de memoria simplificado (heap allocator).
 *
 * ORGANIZACAO DA MEMORIA (Lista Encadeada Implicita)
 * --------------------------------------------------
 * O heap e um unico vetor continuo de bytes. Ele e dividido em blocos, e cada
 * bloco comeca com um CABECALHO (metadados) seguido da AREA DE DADOS:
 *
 *   +-----------+----------------+-----------+----------------+-----
 *   | cabecalho |     dados      | cabecalho |     dados      | ...
 *   +-----------+----------------+-----------+----------------+-----
 *   ^ inicio do heap
 *
 * A lista e "implicita" porque nao existe ponteiro "proximo" guardado no
 * cabecalho: o proximo bloco e encontrado por ARITMETICA DE PONTEIROS,
 * somando ao endereco do bloco atual o tamanho do cabecalho + tamanho dos dados.
 */
#include <stdio.h>
#include "alocador.h"

/* ------------------------------------------------------------------ */
/* Tipos e macros                                                      */
/* ------------------------------------------------------------------ */

/* Cabecalho (metadados) de cada bloco - Capitulo 9 (tipos estruturados). */
typedef struct cabecalho {
    size_t tamanho;   /* tamanho da AREA DE DADOS em bytes (sem o cabecalho) */
    int    livre;     /* 1 = Livre, 0 = Ocupado                               */
} Cabecalho;

/* Arredonda n para cima ate o proximo multiplo de ALINHAMENTO. */
#define ALINHAR(n) (((n) + (ALINHAMENTO - 1)) & ~((size_t)ALINHAMENTO - 1))

/* Tamanho do cabecalho ja alinhado (para que os dados fiquem alinhados). */
#define TAM_CAB ALINHAR(sizeof(Cabecalho))

/* Menor area de dados que vale a pena criar ao dividir um bloco. */
#define MIN_DADOS ALINHAMENTO

/* ------------------------------------------------------------------ */
/* O "heap" simulado                                                   */
/* ------------------------------------------------------------------ */

/* A union garante que o vetor comece num endereco bem alinhado. */
static union {
    unsigned char bytes[TAMANHO_HEAP];
    long long     alinhar_ll;
    double        alinhar_d;
    void         *alinhar_p;
} memoria;

static unsigned char *inicio_heap = memoria.bytes;
static unsigned char *fim_heap    = memoria.bytes + TAMANHO_HEAP;
static int inicializado = 0;

/* ------------------------------------------------------------------ */
/* Funcoes auxiliares de aritmetica de ponteiros                       */
/* ------------------------------------------------------------------ */

/* Primeiro bloco do heap. */
static Cabecalho *primeiro_bloco(void) {
    return (Cabecalho *)inicio_heap;
}

/* Proximo bloco: avanca (cabecalho + dados) bytes a partir do bloco atual.
 * Retorna NULL quando passar do fim do heap. */
static Cabecalho *proximo_bloco(Cabecalho *b) {
    unsigned char *p = (unsigned char *)b + TAM_CAB + b->tamanho;
    if (p >= fim_heap)
        return NULL;
    return (Cabecalho *)p;
}

/* Endereco da area de dados de um bloco (logo apos o cabecalho). */
static void *dados_do_bloco(Cabecalho *b) {
    return (unsigned char *)b + TAM_CAB;
}

/* Cabecalho a partir do ponteiro de dados (anda TAM_CAB bytes para tras). */
static Cabecalho *bloco_dos_dados(void *ptr) {
    return (Cabecalho *)((unsigned char *)ptr - TAM_CAB);
}

/* ------------------------------------------------------------------ */
/* API                                                                 */
/* ------------------------------------------------------------------ */

void heap_inicializar(void) {
    Cabecalho *b = primeiro_bloco();
    b->tamanho = TAMANHO_HEAP - TAM_CAB;  /* um unico bloco livre gigante */
    b->livre   = 1;
    inicializado = 1;
}

void *meu_malloc(size_t size) {
    Cabecalho *b;

    if (!inicializado)
        heap_inicializar();

    if (size == 0 || size > TAMANHO_HEAP)
        return NULL;

    size = ALINHAR(size);

    /* FIRST-FIT: percorre a lista implicita e para no PRIMEIRO bloco livre
     * com espaco suficiente. */
    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b)) {
        if (b->livre && b->tamanho >= size) {

            /* DIVISAO (split): se sobrar espaco para um novo cabecalho e
             * pelo menos MIN_DADOS bytes, quebra o bloco em dois. */
            if (b->tamanho >= size + TAM_CAB + MIN_DADOS) {
                Cabecalho *resto = (Cabecalho *)((unsigned char *)b + TAM_CAB + size);
                resto->tamanho = b->tamanho - size - TAM_CAB;
                resto->livre   = 1;
                b->tamanho     = size;
            }
            /* Caso contrario o bloco inteiro e entregue (pequena sobra interna). */

            b->livre = 0;
            return dados_do_bloco(b);
        }
    }

    /* Nenhum bloco livre continuo grande o suficiente: memoria esgotada. */
    return NULL;
}

void meu_free(void *ptr) {
    Cabecalho *b, *anterior = NULL, *alvo = NULL, *prox;

    if (ptr == NULL || !inicializado)
        return;

    /* Validacao: o ponteiro precisa estar dentro do heap... */
    if ((unsigned char *)ptr < inicio_heap + TAM_CAB ||
        (unsigned char *)ptr >= fim_heap) {
        printf("  [aviso] meu_free(%p): ponteiro fora do heap - ignorado.\n", ptr);
        return;
    }

    /* ...e ser exatamente o inicio da area de dados de algum bloco.
     * Na mesma varredura guardamos o bloco ANTERIOR (necessario para a
     * coalescencia com o vizinho da esquerda, ja que a lista e implicita
     * e so pode ser percorrida para frente). */
    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b)) {
        if (dados_do_bloco(b) == ptr) {
            alvo = b;
            break;
        }
        anterior = b;
    }

    if (alvo == NULL) {
        printf("  [aviso] meu_free(%p): nao corresponde a um bloco alocado - ignorado.\n", ptr);
        return;
    }
    if (alvo->livre) {
        printf("  [aviso] meu_free(%p): liberacao dupla (double free) - ignorado.\n", ptr);
        return;
    }

    /* Marca como livre. */
    alvo->livre = 1;

    /* COALESCENCIA com o PROXIMO bloco (vizinho da direita). */
    prox = proximo_bloco(alvo);
    if (prox != NULL && prox->livre) {
        alvo->tamanho += TAM_CAB + prox->tamanho;  /* engole o cabecalho e os dados */
    }

    /* COALESCENCIA com o bloco ANTERIOR (vizinho da esquerda). */
    if (anterior != NULL && anterior->livre) {
        anterior->tamanho += TAM_CAB + alvo->tamanho;
    }
}

/* ------------------------------------------------------------------ */
/* Visualizacao                                                        */
/* ------------------------------------------------------------------ */

#define BLOCOS_POR_LINHA 3

void heap_dump(void) {
    Cabecalho *b;
    int i = 0;
    size_t total_livre = 0, total_ocupado = 0, maior_livre = 0, n_livres = 0;

    if (!inicializado)
        heap_inicializar();

    printf("\n================================ HEAP DUMP ================================\n");
    printf(" Inicio: %p   Fim: %p   Total: %u bytes   Cabecalho: %u bytes\n",
           (void *)inicio_heap, (void *)fim_heap,
           (unsigned)TAMANHO_HEAP, (unsigned)TAM_CAB);
    printf("---------------------------------------------------------------------------\n");
    printf(" %-3s | %-18s | %-9s | %-10s | %-10s | %s\n",
           "#", "Endereco (dados)", "Offset", "Dados (B)", "Total (B)", "Estado");
    printf("---------------------------------------------------------------------------\n");

    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b), i++) {
        printf(" %-3d | %-18p | %-9lu | %-10lu | %-10lu | %s\n",
               i,
               dados_do_bloco(b),
               (unsigned long)((unsigned char *)b - inicio_heap),
               (unsigned long)b->tamanho,
               (unsigned long)(b->tamanho + TAM_CAB),
               b->livre ? "Livre" : "Ocupado");

        if (b->livre) {
            total_livre += b->tamanho;
            n_livres++;
            if (b->tamanho > maior_livre)
                maior_livre = b->tamanho;
        } else {
            total_ocupado += b->tamanho;
        }
    }
    printf("---------------------------------------------------------------------------\n");

    /* Mapa grafico da memoria: cada bloco e desenhado como [CAB][DADOS],
     * na ordem em que aparece no heap (BLOCOS_POR_LINHA blocos por linha). */
    printf(" Mapa da memoria (enderecos crescentes, da esquerda para a direita):\n");
    {
        Cabecalho *inicio_linha = primeiro_bloco();
        while (inicio_linha != NULL) {
            Cabecalho *fim_linha = inicio_linha;
            int n, k;

            for (n = 0; n < BLOCOS_POR_LINHA && fim_linha != NULL; n++)
                fim_linha = proximo_bloco(fim_linha);

            /* borda superior */
            printf(" ");
            for (b = inicio_linha; b != fim_linha; b = proximo_bloco(b))
                printf("+-----+------------------");
            printf("+\n ");
            /* conteudo */
            for (b = inicio_linha; b != fim_linha; b = proximo_bloco(b))
                printf("| CAB | %-7s %7lu B", b->livre ? "LIVRE" : "OCUPADO",
                       (unsigned long)b->tamanho);
            printf("|\n ");
            /* preenchimento visual: '#' ocupado, '.' livre */
            for (b = inicio_linha; b != fim_linha; b = proximo_bloco(b)) {
                printf("| %3u | ", (unsigned)TAM_CAB);
                for (k = 0; k < 17; k++)
                    putchar(b->livre ? '.' : '#');
            }
            printf("|\n ");
            /* borda inferior */
            for (b = inicio_linha; b != fim_linha; b = proximo_bloco(b))
                printf("+-----+------------------");
            printf("+\n");

            inicio_linha = fim_linha;
        }
    }
    printf(" (CAB = cabecalho de %u bytes, '#' = Ocupado, '.' = Livre)\n",
           (unsigned)TAM_CAB);

    printf(" Blocos: %d (livres: %lu)   Ocupado: %lu B   Livre: %lu B   Maior livre: %lu B\n",
           i, (unsigned long)n_livres, (unsigned long)total_ocupado,
           (unsigned long)total_livre, (unsigned long)maior_livre);
    if (total_livre > 0)
        printf(" Fragmentacao externa: %.2f%%  (1 - maior_livre / total_livre)\n",
               100.0 * (1.0 - (double)maior_livre / (double)total_livre));
    printf("===========================================================================\n\n");
}

/* ------------------------------------------------------------------ */
/* Auxiliares para os testes                                           */
/* ------------------------------------------------------------------ */

size_t heap_num_blocos(void) {
    size_t n = 0;
    Cabecalho *b;
    if (!inicializado) heap_inicializar();
    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b))
        n++;
    return n;
}

size_t heap_num_blocos_livres(void) {
    size_t n = 0;
    Cabecalho *b;
    if (!inicializado) heap_inicializar();
    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b))
        if (b->livre) n++;
    return n;
}

size_t heap_maior_livre(void) {
    size_t m = 0;
    Cabecalho *b;
    if (!inicializado) heap_inicializar();
    for (b = primeiro_bloco(); b != NULL; b = proximo_bloco(b))
        if (b->livre && b->tamanho > m) m = b->tamanho;
    return m;
}

size_t heap_tamanho_bloco(void *ptr) {
    return ptr ? bloco_dos_dados(ptr)->tamanho : 0;
}
