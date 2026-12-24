/*
 * ============================================================================
 *  PROJETO 4 - Compressor e Descompressor de Arquivos (Huffman)
 *  Compressao sem perdas baseada no Algoritmo de Huffman
 *
 *  Compilar:  gcc -std=c99 -O2 -Wall -Wextra -pedantic -o huffman huffman.c -lm
 *  Executar:
 *     ./huffman                          -> roda os casos de teste obrigatorios
 *     ./huffman c entrada saida.huff     -> comprime um arquivo
 *     ./huffman d entrada.huff saida     -> descomprime um arquivo
 *     (acrescente -v no final para exibir a arvore completa)
 *
 *  Formato do arquivo .huff (todos os inteiros em little-endian):
 *     4 bytes   assinatura "HUFF"
 *     4 bytes   tamanho do arquivo original (em bytes)
 *     2 bytes   quantidade K de simbolos distintos (0 a 256)
 *     K x 5     tabela de frequencias: 1 byte (simbolo) + 4 bytes (frequencia)
 *     resto     dados compactados, bit a bit (bit mais significativo primeiro);
 *               o ultimo byte e completado com zeros.
 * ============================================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define NUM_SIMBOLOS   256
#define ASSINATURA     "HUFF"
#define TAM_ASSINATURA 4
#define TAM_MAX_ARQ    0xFFFFFFFFUL  /* limite do campo de 4 bytes do cabecalho */
#define FOLHAS_ARVORE_COMPLETA 16    /* ate esse numero de folhas a arvore sai inteira */
#define PROF_ARVORE_RESUMIDA   4     /* senao, mostra so ate essa profundidade */

/* ------------------------------------------------------------------------ */
/* Estruturas de dados                                                      */
/* ------------------------------------------------------------------------ */

/* No da Arvore Binaria de Huffman (Cap. 16).
 * Folha: guarda um byte do arquivo. No interno: soma das frequencias dos filhos. */
typedef struct no {
    unsigned char byte;     /* simbolo (so vale nas folhas)                    */
    unsigned long freq;     /* frequencia do simbolo / da subarvore            */
    int ordem;              /* desempate: folhas 0..255, internos 256, 257, ... */
    struct no *esq;         /* filho esquerdo -> bit 0                         */
    struct no *dir;         /* filho direito  -> bit 1                         */
} No;

/* Min-Heap de arvores (Lista de Prioridade, Cap. 20), guardada num vetor:
 * filhos de i estao em 2i+1 e 2i+2; pai de i esta em (i-1)/2. */
typedef struct {
    No **v;
    int tam;
    int cap;
} MinHeap;

/* Tabela de codigos: codigo[b] e a cadeia de '0'/'1' do byte b (Cap. 8). */
typedef struct {
    char codigo[NUM_SIMBOLOS][NUM_SIMBOLOS + 1];
    int tamanho[NUM_SIMBOLOS];
} TabelaCodigos;

/* Escrita e leitura bit a bit (Cap. 18). */
typedef struct {
    FILE *arq;
    unsigned char buffer;   /* bits acumulados ainda nao gravados */
    int qtd;                /* quantos bits ha no buffer (0 a 7)  */
    unsigned long bytes;    /* bytes ja gravados                  */
} EscritorBits;

typedef struct {
    FILE *arq;
    unsigned char buffer;
    int qtd;
} LeitorBits;

/* Relatorio estatistico de uma compressao/descompressao. */
typedef struct {
    unsigned long original;       /* bytes do arquivo original              */
    unsigned long comprimido;     /* bytes do arquivo .huff (total)          */
    unsigned long cabecalho;      /* bytes do cabecalho                      */
    unsigned long bits_dados;     /* bits uteis dos dados compactados        */
    int simbolos;                 /* simbolos distintos                      */
    double entropia;              /* entropia de Shannon (bits por simbolo)  */
    double bits_medios;           /* tamanho medio do codigo de Huffman      */
    double segundos;
} Estatisticas;

/* ------------------------------------------------------------------------ */
/* Arvore de Huffman                                                        */
/* ------------------------------------------------------------------------ */

static No *no_criar(unsigned char byte, unsigned long freq, int ordem, No *esq, No *dir)
{
    No *n = (No *)malloc(sizeof(No));
    if (n == NULL) {
        printf("[ERRO] memoria insuficiente\n");
        exit(1);
    }
    n->byte = byte;
    n->freq = freq;
    n->ordem = ordem;
    n->esq = esq;
    n->dir = dir;
    return n;
}

static int eh_folha(const No *n)
{
    return n->esq == NULL && n->dir == NULL;
}

static void arvore_liberar(No *n)
{
    if (n == NULL) return;
    arvore_liberar(n->esq);
    arvore_liberar(n->dir);
    free(n);
}

static int contar_folhas(const No *n)
{
    if (n == NULL) return 0;
    if (eh_folha(n)) return 1;
    return contar_folhas(n->esq) + contar_folhas(n->dir);
}

static int altura(const No *n)
{
    int ae, ad;
    if (n == NULL || eh_folha(n)) return 0;
    ae = altura(n->esq);
    ad = altura(n->dir);
    return 1 + (ae > ad ? ae : ad);
}

/* ------------------------------------------------------------------------ */
/* Min-Heap                                                                 */
/* ------------------------------------------------------------------------ */

/* Prioridade: menor frequencia primeiro; empate decidido pelo campo ordem.
 * O desempate fixo garante que compressor e descompressor montem a mesma
 * arvore a partir da mesma tabela de frequencias. */
static int tem_prioridade(const No *a, const No *b)
{
    if (a->freq != b->freq) return a->freq < b->freq;
    return a->ordem < b->ordem;
}

static MinHeap *heap_criar(int cap)
{
    MinHeap *h = (MinHeap *)malloc(sizeof(MinHeap));
    if (h != NULL) h->v = (No **)malloc((size_t)cap * sizeof(No *));
    if (h == NULL || h->v == NULL) {
        printf("[ERRO] memoria insuficiente\n");
        exit(1);
    }
    h->tam = 0;
    h->cap = cap;
    return h;
}

static void heap_liberar(MinHeap *h)
{
    free(h->v);
    free(h);
}

static void heap_trocar(MinHeap *h, int i, int j)
{
    No *t = h->v[i];
    h->v[i] = h->v[j];
    h->v[j] = t;
}

static void heap_subir(MinHeap *h, int i)
{
    while (i > 0) {
        int pai = (i - 1) / 2;
        if (!tem_prioridade(h->v[i], h->v[pai])) break;
        heap_trocar(h, i, pai);
        i = pai;
    }
}

static void heap_descer(MinHeap *h, int i)
{
    for (;;) {
        int esq = 2 * i + 1, dir = 2 * i + 2, menor = i;
        if (esq < h->tam && tem_prioridade(h->v[esq], h->v[menor])) menor = esq;
        if (dir < h->tam && tem_prioridade(h->v[dir], h->v[menor])) menor = dir;
        if (menor == i) break;
        heap_trocar(h, i, menor);
        i = menor;
    }
}

static void heap_inserir(MinHeap *h, No *n)
{
    h->v[h->tam] = n;
    heap_subir(h, h->tam);
    h->tam++;
}

static No *heap_remover_min(MinHeap *h)
{
    No *min = h->v[0];
    h->tam--;
    if (h->tam > 0) {
        h->v[0] = h->v[h->tam];
        heap_descer(h, 0);
    }
    return min;
}

/* Constroi a Arvore de Huffman a partir da tabela de frequencias.
 * Devolve NULL se nenhum byte tem frequencia > 0 (arquivo vazio). */
static No *construir_arvore(const unsigned long freq[NUM_SIMBOLOS], int mostrar_passos)
{
    MinHeap *h;
    No *raiz;
    int b, proxima_ordem = NUM_SIMBOLOS, passo = 1;

    h = heap_criar(NUM_SIMBOLOS);
    for (b = 0; b < NUM_SIMBOLOS; b++)
        if (freq[b] > 0)
            heap_inserir(h, no_criar((unsigned char)b, freq[b], b, NULL, NULL));

    if (h->tam == 0) {
        heap_liberar(h);
        return NULL;
    }

    if (mostrar_passos) printf("  Construcao da arvore (cada passo une os 2 menores da Min-Heap):\n");
    while (h->tam > 1) {
        No *a = heap_remover_min(h);
        No *c = heap_remover_min(h);
        No *pai = no_criar(0, a->freq + c->freq, proxima_ordem++, a, c);
        if (mostrar_passos)
            printf("    passo %2d: %lu + %lu -> no interno com %lu\n",
                   passo++, a->freq, c->freq, pai->freq);
        heap_inserir(h, pai);
    }
    raiz = heap_remover_min(h);
    heap_liberar(h);
    return raiz;
}

/* Percorre a arvore: esquerda acrescenta '0', direita acrescenta '1'. */
static void gerar_codigos_rec(const No *n, char *caminho, int prof, TabelaCodigos *t)
{
    if (eh_folha(n)) {
        caminho[prof] = '\0';
        strcpy(t->codigo[n->byte], caminho);
        t->tamanho[n->byte] = prof;
        return;
    }
    caminho[prof] = '0';
    gerar_codigos_rec(n->esq, caminho, prof + 1, t);
    caminho[prof] = '1';
    gerar_codigos_rec(n->dir, caminho, prof + 1, t);
}

static void gerar_codigos(const No *raiz, TabelaCodigos *t)
{
    char caminho[NUM_SIMBOLOS + 1];
    memset(t, 0, sizeof(*t));
    if (raiz == NULL) return;
    if (eh_folha(raiz)) {
        /* Simbolo unico: a raiz ja e folha, o caminho teria tamanho 0.
         * Por convencao o simbolo recebe o codigo "0" (1 bit). */
        strcpy(t->codigo[raiz->byte], "0");
        t->tamanho[raiz->byte] = 1;
        return;
    }
    gerar_codigos_rec(raiz, caminho, 0, t);
}

/* ------------------------------------------------------------------------ */
/* Visualizacao                                                             */
/* ------------------------------------------------------------------------ */

static void imprimir_simbolo(unsigned char b)
{
    if (b >= 32 && b <= 126) printf("'%c'", b);
    else printf("0x%02X", b);
}

static void imprimir_arvore_rec(const No *n, char *prefixo, int tam_prefixo,
                                char *caminho, int prof, int prof_max)
{
    int lado;
    const No *filhos[2];
    filhos[0] = n->esq;
    filhos[1] = n->dir;

    for (lado = 0; lado < 2; lado++) {
        const No *f = filhos[lado];
        int ultimo = (lado == 1);

        caminho[prof] = (char)('0' + lado);
        caminho[prof + 1] = '\0';
        printf("%s%s%d-- ", prefixo, ultimo ? "`--" : "|--", lado);

        if (eh_folha(f)) {
            imprimir_simbolo(f->byte);
            printf(" freq=%lu  codigo=%s\n", f->freq, caminho);
        } else if (prof + 1 >= prof_max) {
            printf("[%lu]  ... subarvore com %d folhas omitida\n", f->freq, contar_folhas(f));
        } else {
            printf("[%lu]\n", f->freq);
            strcpy(prefixo + tam_prefixo, ultimo ? "      " : "|     ");
            imprimir_arvore_rec(f, prefixo, tam_prefixo + 6, caminho, prof + 1, prof_max);
            prefixo[tam_prefixo] = '\0';
        }
    }
}

/* Exibe a arvore indentada. Nos internos aparecem como [frequencia];
 * folhas mostram o simbolo, a frequencia e o codigo gerado. */
static void imprimir_arvore(const No *raiz, int completa)
{
    char *prefixo, caminho[NUM_SIMBOLOS + 2];
    int folhas, prof_max;

    printf("\n  Arvore de Huffman ([n] = no interno com frequencia n; 0 = esquerda, 1 = direita):\n");
    if (raiz == NULL) {
        printf("    (arvore vazia: o arquivo nao tem nenhum byte)\n");
        return;
    }
    folhas = contar_folhas(raiz);
    if (eh_folha(raiz)) {
        printf("    ");
        imprimir_simbolo(raiz->byte);
        printf(" freq=%lu  codigo=0   (simbolo unico: a raiz ja e folha)\n", raiz->freq);
        return;
    }
    prof_max = (completa || folhas <= FOLHAS_ARVORE_COMPLETA) ? NUM_SIMBOLOS + 1
                                                              : PROF_ARVORE_RESUMIDA;
    prefixo = (char *)malloc((size_t)(NUM_SIMBOLOS + 2) * 6 + 8);
    strcpy(prefixo, "    ");
    printf("    [%lu]  raiz  (%d folhas, altura %d)\n", raiz->freq, folhas, altura(raiz));
    imprimir_arvore_rec(raiz, prefixo, 4, caminho, 0, prof_max);
    if (prof_max <= NUM_SIMBOLOS)
        printf("    (mostrando ate a profundidade %d; use -v para ver a arvore inteira)\n", prof_max);
    free(prefixo);
}

/* Lista os codigos em ordem decrescente de frequencia (no maximo 'limite'). */
static void imprimir_tabela_codigos(const unsigned long freq[NUM_SIMBOLOS],
                                    const TabelaCodigos *t, int limite)
{
    int ordem[NUM_SIMBOLOS], n = 0, i, j;

    for (i = 0; i < NUM_SIMBOLOS; i++)
        if (freq[i] > 0) ordem[n++] = i;
    /* ordenacao por insercao: frequencia decrescente, depois byte crescente */
    for (i = 1; i < n; i++) {
        int x = ordem[i];
        j = i - 1;
        while (j >= 0 && (freq[ordem[j]] < freq[x] ||
                          (freq[ordem[j]] == freq[x] && ordem[j] > x))) {
            ordem[j + 1] = ordem[j];
            j--;
        }
        ordem[j + 1] = x;
    }
    if (n == 0) return;

    printf("\n  Tabela de codigos (%d simbolos%s):\n", n,
           n > limite ? ", mostrando os mais frequentes" : "");
    printf("    simbolo   frequencia   bits   codigo\n");
    for (i = 0; i < n && i < limite; i++) {
        int b = ordem[i];
        printf("    ");
        imprimir_simbolo((unsigned char)b);
        printf("%*s%12lu   %4d   %s\n", (b >= 32 && b <= 126) ? 6 : 5, "",
               freq[b], t->tamanho[b], t->codigo[b]);
    }
    if (n > limite) printf("    ... mais %d simbolos\n", n - limite);
}

static void imprimir_relatorio(const char *titulo, const Estatisticas *e)
{
    printf("\n  +---------------- RELATORIO: %s ----------------\n", titulo);
    printf("  | Tamanho original ......... %10lu bytes\n", e->original);
    printf("  | Tamanho comprimido ....... %10lu bytes  (cabecalho %lu + dados %lu)\n",
           e->comprimido, e->cabecalho, e->comprimido - e->cabecalho);
    if (e->original > 0) {
        double taxa = 100.0 * (double)e->comprimido / (double)e->original;
        printf("  | Taxa de compressao ....... %9.2f %%  (comprimido / original)\n", taxa);
        printf("  | Economia de espaco ....... %9.2f %%\n", 100.0 - taxa);
        printf("  | Simbolos distintos ....... %10d\n", e->simbolos);
        printf("  | Bits medios por byte ..... %10.3f  (era 8)\n", e->bits_medios);
        printf("  | Entropia de Shannon ...... %10.3f  (limite teorico)\n", e->entropia);
    } else {
        printf("  | Taxa de compressao ....... indefinida (arquivo original vazio)\n");
    }
    printf("  | Tempo .................... %10.4f s\n", e->segundos);
    printf("  +----------------------------------------------------------\n");
}

/* ------------------------------------------------------------------------ */
/* E/S binaria e bit a bit                                                  */
/* ------------------------------------------------------------------------ */

static void escrever_u32(FILE *f, unsigned long v)
{
    int i;
    for (i = 0; i < 4; i++) fputc((int)((v >> (8 * i)) & 0xFFUL), f);
}

static void escrever_u16(FILE *f, unsigned int v)
{
    fputc((int)(v & 0xFFu), f);
    fputc((int)((v >> 8) & 0xFFu), f);
}

static int ler_u32(FILE *f, unsigned long *v)
{
    int i, c;
    *v = 0;
    for (i = 0; i < 4; i++) {
        if ((c = fgetc(f)) == EOF) return 0;
        *v |= ((unsigned long)c) << (8 * i);
    }
    return 1;
}

static int ler_u16(FILE *f, unsigned int *v)
{
    int lo = fgetc(f), hi = fgetc(f);
    if (lo == EOF || hi == EOF) return 0;
    *v = (unsigned int)lo | ((unsigned int)hi << 8);
    return 1;
}

/* Empurra um bit para dentro do buffer; a cada 8 bits grava um byte. */
static void escrever_bit(EscritorBits *e, int bit)
{
    e->buffer = (unsigned char)((e->buffer << 1) | (bit & 1));
    e->qtd++;
    if (e->qtd == 8) {
        fputc(e->buffer, e->arq);
        e->bytes++;
        e->buffer = 0;
        e->qtd = 0;
    }
}

/* Grava o ultimo byte incompleto, alinhando os bits a esquerda. */
static void descarregar_bits(EscritorBits *e)
{
    if (e->qtd > 0) {
        e->buffer = (unsigned char)(e->buffer << (8 - e->qtd));
        fputc(e->buffer, e->arq);
        e->bytes++;
        e->buffer = 0;
        e->qtd = 0;
    }
}

/* Devolve o proximo bit (0 ou 1), ou -1 se o arquivo acabou. */
static int ler_bit(LeitorBits *l)
{
    int bit;
    if (l->qtd == 0) {
        int c = fgetc(l->arq);
        if (c == EOF) return -1;
        l->buffer = (unsigned char)c;
        l->qtd = 8;
    }
    bit = (l->buffer >> 7) & 1;
    l->buffer = (unsigned char)(l->buffer << 1);
    l->qtd--;
    return bit;
}

static void calcular_medidas(const unsigned long freq[NUM_SIMBOLOS], const TabelaCodigos *t,
                             unsigned long total, Estatisticas *e)
{
    int b;
    e->simbolos = 0;
    e->entropia = 0.0;
    e->bits_medios = 0.0;
    e->bits_dados = 0;
    for (b = 0; b < NUM_SIMBOLOS; b++) {
        if (freq[b] == 0) continue;
        e->simbolos++;
        e->bits_dados += freq[b] * (unsigned long)t->tamanho[b];
        {
            double p = (double)freq[b] / (double)total;
            e->entropia -= p * (log(p) / log(2.0));
        }
    }
    if (total > 0) e->bits_medios = (double)e->bits_dados / (double)total;
}

/* ------------------------------------------------------------------------ */
/* Compressao                                                               */
/* ------------------------------------------------------------------------ */

/* Devolve 0 em caso de sucesso.
 * mostrar: 0 = silencioso, 1 = arvore + tabela + relatorio, 2 = idem com arvore completa */
int comprimir(const char *nome_entrada, const char *nome_saida, Estatisticas *est, int mostrar)
{
    unsigned long freq[NUM_SIMBOLOS] = {0};
    unsigned long total = 0;
    FILE *ent, *sai;
    No *raiz;
    TabelaCodigos *tab;
    EscritorBits escritor;
    Estatisticas e;
    clock_t inicio = clock();
    int c, b;

    memset(&e, 0, sizeof(e));

    /* 1) Leitura do arquivo e contagem de frequencias */
    ent = fopen(nome_entrada, "rb");
    if (ent == NULL) {
        printf("[ERRO] nao foi possivel abrir '%s'\n", nome_entrada);
        return 1;
    }
    while ((c = fgetc(ent)) != EOF) {
        if (total == TAM_MAX_ARQ) {
            printf("[ERRO] arquivo maior que 4 GB nao e suportado\n");
            fclose(ent);
            return 1;
        }
        freq[c]++;
        total++;
    }

    /* 2) e 3) Min-Heap e Arvore de Huffman;  4) geracao dos codigos */
    raiz = construir_arvore(freq, 0);
    tab = (TabelaCodigos *)malloc(sizeof(TabelaCodigos));
    if (tab == NULL) {
        printf("[ERRO] memoria insuficiente\n");
        exit(1);
    }
    gerar_codigos(raiz, tab);

    /* 5) Gravacao do cabecalho */
    sai = fopen(nome_saida, "wb");
    if (sai == NULL) {
        printf("[ERRO] nao foi possivel criar '%s'\n", nome_saida);
        fclose(ent);
        arvore_liberar(raiz);
        free(tab);
        return 1;
    }
    fwrite(ASSINATURA, 1, TAM_ASSINATURA, sai);
    escrever_u32(sai, total);
    calcular_medidas(freq, tab, total, &e);
    escrever_u16(sai, (unsigned int)e.simbolos);
    for (b = 0; b < NUM_SIMBOLOS; b++) {
        if (freq[b] > 0) {
            fputc(b, sai);
            escrever_u32(sai, freq[b]);
        }
    }
    e.cabecalho = TAM_ASSINATURA + 4 + 2 + 5UL * (unsigned long)e.simbolos;

    /* 5) Gravacao dos dados compactados, bit a bit */
    rewind(ent);
    escritor.arq = sai;
    escritor.buffer = 0;
    escritor.qtd = 0;
    escritor.bytes = 0;
    while ((c = fgetc(ent)) != EOF) {
        const char *p;
        for (p = tab->codigo[c]; *p != '\0'; p++)
            escrever_bit(&escritor, *p == '1');
    }
    descarregar_bits(&escritor);

    if (ferror(ent) || ferror(sai)) {
        printf("[ERRO] falha de leitura/gravacao\n");
        fclose(ent);
        fclose(sai);
        arvore_liberar(raiz);
        free(tab);
        return 1;
    }
    fclose(ent);
    fclose(sai);

    e.original = total;
    e.comprimido = e.cabecalho + escritor.bytes;
    e.segundos = (double)(clock() - inicio) / CLOCKS_PER_SEC;

    if (mostrar) {
        imprimir_arvore(raiz, mostrar == 2);
        imprimir_tabela_codigos(freq, tab, 12);
        imprimir_relatorio("COMPRESSAO", &e);
    }
    if (est != NULL) *est = e;

    arvore_liberar(raiz);
    free(tab);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Descompressao                                                            */
/* ------------------------------------------------------------------------ */

int descomprimir(const char *nome_entrada, const char *nome_saida, Estatisticas *est, int mostrar)
{
    unsigned long freq[NUM_SIMBOLOS] = {0};
    unsigned long total, soma = 0, i;
    unsigned int k, j;
    char assinatura[TAM_ASSINATURA];
    FILE *ent, *sai;
    No *raiz;
    LeitorBits leitor;
    Estatisticas e;
    clock_t inicio = clock();
    long tam_comprimido;

    memset(&e, 0, sizeof(e));

    ent = fopen(nome_entrada, "rb");
    if (ent == NULL) {
        printf("[ERRO] nao foi possivel abrir '%s'\n", nome_entrada);
        return 1;
    }

    /* 1) Leitura e validacao do cabecalho */
    if (fread(assinatura, 1, TAM_ASSINATURA, ent) != TAM_ASSINATURA ||
        memcmp(assinatura, ASSINATURA, TAM_ASSINATURA) != 0) {
        printf("[ERRO] '%s' nao e um arquivo .huff valido (assinatura incorreta)\n", nome_entrada);
        fclose(ent);
        return 1;
    }
    if (!ler_u32(ent, &total) || !ler_u16(ent, &k) || k > NUM_SIMBOLOS) {
        printf("[ERRO] cabecalho de '%s' corrompido\n", nome_entrada);
        fclose(ent);
        return 1;
    }
    for (j = 0; j < k; j++) {
        int b = fgetc(ent);
        unsigned long f;
        if (b == EOF || !ler_u32(ent, &f) || f == 0 || freq[b] != 0) {
            printf("[ERRO] tabela de frequencias de '%s' corrompida\n", nome_entrada);
            fclose(ent);
            return 1;
        }
        freq[b] = f;
        soma += f;
    }
    if (soma != total) {
        printf("[ERRO] frequencias nao somam o tamanho original em '%s'\n", nome_entrada);
        fclose(ent);
        return 1;
    }

    /* 2) Reconstrucao da arvore (mesma tabela + mesmo desempate = mesma arvore) */
    raiz = construir_arvore(freq, 0);

    sai = fopen(nome_saida, "wb");
    if (sai == NULL) {
        printf("[ERRO] nao foi possivel criar '%s'\n", nome_saida);
        fclose(ent);
        arvore_liberar(raiz);
        return 1;
    }

    /* 3) e 4) Leitura dos bits e traducao: cada bit desce um nivel na arvore;
     * ao chegar numa folha, o byte e gravado e volta-se para a raiz. */
    leitor.arq = ent;
    leitor.buffer = 0;
    leitor.qtd = 0;
    for (i = 0; i < total; i++) {
        const No *n = raiz;
        int bit;
        if (eh_folha(raiz)) {
            if (ler_bit(&leitor) < 0) n = NULL;   /* simbolo unico: 1 bit por byte */
        } else {
            while (!eh_folha(n)) {
                if ((bit = ler_bit(&leitor)) < 0) { n = NULL; break; }
                n = bit ? n->dir : n->esq;
            }
        }
        if (n == NULL) {
            printf("[ERRO] dados de '%s' terminaram antes do esperado (arquivo truncado)\n",
                   nome_entrada);
            fclose(ent);
            fclose(sai);
            arvore_liberar(raiz);
            return 1;
        }
        fputc(n->byte, sai);   /* 5) gravacao do byte original */
    }

    fseek(ent, 0, SEEK_END);
    tam_comprimido = ftell(ent);
    fclose(ent);
    if (ferror(sai)) {
        printf("[ERRO] falha ao gravar '%s'\n", nome_saida);
        fclose(sai);
        arvore_liberar(raiz);
        return 1;
    }
    fclose(sai);

    {
        TabelaCodigos *tab = (TabelaCodigos *)malloc(sizeof(TabelaCodigos));
        gerar_codigos(raiz, tab);
        calcular_medidas(freq, tab, total, &e);
        e.original = total;
        e.comprimido = (unsigned long)tam_comprimido;
        e.cabecalho = TAM_ASSINATURA + 4 + 2 + 5UL * k;
        e.segundos = (double)(clock() - inicio) / CLOCKS_PER_SEC;
        if (mostrar) {
            imprimir_arvore(raiz, mostrar == 2);
            imprimir_relatorio("DESCOMPRESSAO", &e);
        }
        free(tab);
    }
    if (est != NULL) *est = e;
    arvore_liberar(raiz);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Casos de teste                                                           */
/* ------------------------------------------------------------------------ */

static int total_ok = 0, total_falhas = 0;

static void verificar(int condicao, const char *descricao)
{
    if (condicao) {
        printf("  [OK]    %s\n", descricao);
        total_ok++;
    } else {
        printf("  [FALHA] %s\n", descricao);
        total_falhas++;
    }
}

/* Compara dois arquivos byte a byte. Devolve o numero de bytes diferentes
 * (contando a diferenca de tamanho), ou -1 se algum nao abriu. */
static long comparar_arquivos(const char *a, const char *b)
{
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    long diferentes = 0;
    int ca, cb;
    if (fa == NULL || fb == NULL) {
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        return -1;
    }
    do {
        ca = fgetc(fa);
        cb = fgetc(fb);
        if (ca != cb) diferentes++;
    } while (ca != EOF || cb != EOF);
    fclose(fa);
    fclose(fb);
    return diferentes;
}

static long tamanho_arquivo(const char *nome)
{
    FILE *f = fopen(nome, "rb");
    long t;
    if (f == NULL) return -1;
    fseek(f, 0, SEEK_END);
    t = ftell(f);
    fclose(f);
    return t;
}

/* Gerador pseudoaleatorio proprio (xorshift32): nao depende do RAND_MAX
 * do compilador e gera sempre a mesma sequencia. */
static unsigned long semente = 2463534242UL;
static unsigned char byte_aleatorio(void)
{
    semente ^= (semente << 13) & 0xFFFFFFFFUL;
    semente ^= semente >> 17;
    semente ^= (semente << 5) & 0xFFFFFFFFUL;
    return (unsigned char)(semente & 0xFFUL);
}

/* Comprime, descomprime e confere se o restaurado e identico ao original. */
static void ciclo_completo(const char *original, const char *huff, const char *restaurado,
                           int mostrar, Estatisticas *ec)
{
    Estatisticas ed;
    long dif;
    char msg[256];

    printf("\n  >> comprimindo '%s' -> '%s'\n", original, huff);
    verificar(comprimir(original, huff, ec, mostrar) == 0, "compressao concluida sem erro");
    printf("\n  >> descomprimindo '%s' -> '%s'\n", huff, restaurado);
    verificar(descomprimir(huff, restaurado, &ed, 0) == 0, "descompressao concluida sem erro");
    dif = comparar_arquivos(original, restaurado);
    sprintf(msg, "diff original x restaurado = %ld bytes diferentes (%ld bytes conferidos)",
            dif, tamanho_arquivo(original));
    verificar(dif == 0, msg);
}

static void caso_didatico(void)
{
    FILE *f;
    unsigned long freq[NUM_SIMBOLOS] = {0};
    const char *texto = "ABRACADABRA";
    const char *p;
    No *raiz;
    Estatisticas e;

    printf("\n============================================================\n");
    printf(" EXEMPLO DIDATICO: \"%s\"\n", texto);
    printf("============================================================\n");
    for (p = texto; *p; p++) freq[(unsigned char)*p]++;
    raiz = construir_arvore(freq, 1);
    arvore_liberar(raiz);

    f = fopen("teste_abracadabra.txt", "wb");
    fputs(texto, f);
    fclose(f);
    ciclo_completo("teste_abracadabra.txt", "teste_abracadabra.huff",
                   "teste_abracadabra_restaurado.txt", 1, &e);
    verificar(e.bits_dados == 23, "dados ocupam 23 bits (contra 88 bits em ASCII)");
}

static void caso_simbolo_unico(void)
{
    FILE *f;
    long i, n = 10000;
    Estatisticas e;

    printf("\n============================================================\n");
    printf(" CASO 1: ARQUIVO COM SIMBOLO UNICO (%ld x 'A')\n", n);
    printf("============================================================\n");
    f = fopen("teste_unico.txt", "wb");
    for (i = 0; i < n; i++) fputc('A', f);
    fclose(f);

    ciclo_completo("teste_unico.txt", "teste_unico.huff", "teste_unico_restaurado.txt", 1, &e);
    verificar(e.simbolos == 1 && e.bits_dados == (unsigned long)n,
              "arvore com 1 folha: cada byte vira 1 bit (codigo \"0\")");
    verificar(e.comprimido == e.cabecalho + (unsigned long)(n + 7) / 8,
              "tamanho comprimido = cabecalho + n/8 bytes");

    /* variacao: arquivo de 1 unico byte */
    f = fopen("teste_um_byte.txt", "wb");
    fputc('Z', f);
    fclose(f);
    ciclo_completo("teste_um_byte.txt", "teste_um_byte.huff", "teste_um_byte_restaurado.txt", 0, &e);
}

/* Imagem BMP 24 bits 128x128: fundo cinza, um circulo azul e um retangulo
 * laranja, com um leve ruido (+0/+1) em cada canal, como numa foto real. */
static void gerar_bmp(const char *nome)
{
    FILE *f = fopen(nome, "wb");
    int w = 128, h = 128, x, y;
    unsigned long tam_pixels = (unsigned long)w * h * 3, tam = 54 + tam_pixels;

    fputc('B', f); fputc('M', f);
    escrever_u32(f, tam);
    escrever_u32(f, 0);
    escrever_u32(f, 54);
    escrever_u32(f, 40);                /* BITMAPINFOHEADER */
    escrever_u32(f, (unsigned long)w);
    escrever_u32(f, (unsigned long)h);
    escrever_u16(f, 1);
    escrever_u16(f, 24);
    escrever_u32(f, 0);
    escrever_u32(f, tam_pixels);
    escrever_u32(f, 2835);
    escrever_u32(f, 2835);
    escrever_u32(f, 0);
    escrever_u32(f, 0);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            int azul = 220, verde = 220, vermelho = 220;           /* fundo     */
            int dx = x - 45, dy = y - 70;
            if (dx * dx + dy * dy < 30 * 30) {                       /* circulo   */
                azul = 200; verde = 90; vermelho = 40;
            } else if (x > 70 && x < 115 && y > 15 && y < 60) {      /* retangulo */
                azul = 40; verde = 140; vermelho = 240;
            }
            fputc(azul + (byte_aleatorio() & 1), f);   /* BMP grava na ordem B, G, R */
            fputc(verde + (byte_aleatorio() & 1), f);
            fputc(vermelho + (byte_aleatorio() & 1), f);
        }
    fclose(f);
}

static void caso_binario(const char *executavel)
{
    FILE *f;
    char caminho[1024];
    long i;
    Estatisticas e;

    printf("\n============================================================\n");
    printf(" CASO 2: ARQUIVOS BINARIOS IRREGULARES\n");
    printf("============================================================\n");

    /* 2a) uma copia do proprio executavel do programa */
    strncpy(caminho, executavel, sizeof(caminho) - 5);
    caminho[sizeof(caminho) - 5] = '\0';
    f = fopen(caminho, "rb");
    if (f == NULL) {                    /* no Windows argv[0] pode vir sem ".exe" */
        strcat(caminho, ".exe");
        f = fopen(caminho, "rb");
    }
    if (f != NULL) {
        FILE *copia = fopen("teste_executavel.exe", "wb");
        int c;
        while ((c = fgetc(f)) != EOF) fputc(c, copia);
        fclose(copia);
        fclose(f);
        printf("\n  -- 2a) Arquivo executavel (copia do proprio programa compilado)\n");
        ciclo_completo("teste_executavel.exe", "teste_executavel.huff",
                       "teste_executavel_restaurado.exe", 1, &e);
        verificar(e.simbolos > 200, "executavel usa quase todos os 256 valores de byte");
    } else {
        printf("  (executavel nao encontrado em '%s'; caso 2a ignorado)\n", executavel);
    }

    /* 2b) imagem BMP */
    printf("\n  -- 2b) Imagem BMP 128x128 (24 bits)\n");
    gerar_bmp("teste_imagem.bmp");
    ciclo_completo("teste_imagem.bmp", "teste_imagem.huff", "teste_imagem_restaurada.bmp", 1, &e);

    /* 2c) bytes aleatorios: pior caso (quase nada a comprimir) */
    printf("\n  -- 2c) 50 000 bytes aleatorios (pior caso para Huffman)\n");
    f = fopen("teste_aleatorio.bin", "wb");
    for (i = 0; i < 50000; i++) fputc(byte_aleatorio(), f);
    fclose(f);
    ciclo_completo("teste_aleatorio.bin", "teste_aleatorio.huff",
                   "teste_aleatorio_restaurado.bin", 1, &e);
    verificar(e.bits_medios > 7.9, "dados aleatorios: codigo medio ~8 bits (incompressivel)");
}

static void caso_vazio(void)
{
    FILE *f;
    Estatisticas e;

    printf("\n============================================================\n");
    printf(" CASO 3: ARQUIVO VAZIO (0 bytes)\n");
    printf("============================================================\n");
    f = fopen("teste_vazio.txt", "wb");
    fclose(f);

    ciclo_completo("teste_vazio.txt", "teste_vazio.huff", "teste_vazio_restaurado.txt", 1, &e);
    verificar(e.simbolos == 0 && e.comprimido == 10,
              ".huff tem so o cabecalho minimo (10 bytes) e nenhum dado");
    verificar(tamanho_arquivo("teste_vazio_restaurado.txt") == 0, "arquivo restaurado tem 0 bytes");
}

static void caso_texto(void)
{
    FILE *f;
    int i;
    Estatisticas e;
    const char *paragrafo =
        "O algoritmo de Huffman atribui codigos curtos aos bytes mais frequentes "
        "e codigos longos aos mais raros. Como nenhum codigo e prefixo de outro, "
        "a decodificacao nao precisa de separadores entre os simbolos.\n";

    printf("\n============================================================\n");
    printf(" EXTRA: ARQUIVO DE TEXTO\n");
    printf("============================================================\n");
    f = fopen("teste_texto.txt", "wb");
    for (i = 0; i < 300; i++) fputs(paragrafo, f);
    fclose(f);
    ciclo_completo("teste_texto.txt", "teste_texto.huff", "teste_texto_restaurado.txt", 1, &e);
    verificar(e.comprimido < e.original * 6 / 10, "texto comprimido para menos de 60% do original");
}

static void caso_erros(void)
{
    FILE *f, *g;
    long i, tam;

    printf("\n============================================================\n");
    printf(" EXTRA: TRATAMENTO DE ERROS\n");
    printf("============================================================\n");
    verificar(comprimir("nao_existe.txt", "x.huff", NULL, 0) != 0,
              "arquivo de entrada inexistente e recusado");

    f = fopen("teste_falso.huff", "wb");
    fputs("isto nao e um arquivo huffman", f);
    fclose(f);
    verificar(descomprimir("teste_falso.huff", "x.out", NULL, 0) != 0,
              "arquivo sem a assinatura HUFF e recusado");

    /* copia teste_texto.huff pela metade -> arquivo truncado */
    tam = tamanho_arquivo("teste_texto.huff");
    f = fopen("teste_texto.huff", "rb");
    g = fopen("teste_truncado.huff", "wb");
    for (i = 0; i < tam / 2; i++) fputc(fgetc(f), g);
    fclose(f);
    fclose(g);
    verificar(descomprimir("teste_truncado.huff", "x.out", NULL, 0) != 0,
              "arquivo .huff truncado e detectado");
    remove("x.out");
}

static void rodar_testes(const char *executavel)
{
    printf("############################################################\n");
    printf(" PROJETO 4 - COMPRESSOR/DESCOMPRESSOR DE HUFFMAN: TESTES\n");
    printf("############################################################\n");
    caso_didatico();
    caso_simbolo_unico();
    caso_binario(executavel);
    caso_vazio();
    caso_texto();
    caso_erros();
    printf("\n============================================================\n");
    printf(" RESULTADO: %d OK, %d falhas\n", total_ok, total_falhas);
    printf("============================================================\n");
}

/* ------------------------------------------------------------------------ */

static void uso(void)
{
    printf("Uso:\n");
    printf("  huffman                          roda os casos de teste\n");
    printf("  huffman c entrada saida.huff     comprime\n");
    printf("  huffman d entrada.huff saida     descomprime\n");
    printf("  (acrescente -v para exibir a arvore completa)\n");
}

int main(int argc, char *argv[])
{
    int mostrar;

    if (argc == 1) {
        rodar_testes(argv[0]);
        return total_falhas == 0 ? 0 : 1;
    }
    if ((argc == 4 || argc == 5) && strlen(argv[1]) == 1) {
        mostrar = (argc == 5 && strcmp(argv[4], "-v") == 0) ? 2 : 1;
        if (argv[1][0] == 'c') return comprimir(argv[2], argv[3], NULL, mostrar);
        if (argv[1][0] == 'd') return descomprimir(argv[2], argv[3], NULL, mostrar);
    }
    uso();
    return 1;
}
