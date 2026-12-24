/*
 * ============================================================================
 *  PROJETO 5 - Roteador de Pacotes e Topologia de Rede
 *  Roteamento em grafo ponderado com o Algoritmo de Dijkstra e Min-Heap
 *
 *  Compilar:  gcc -std=c99 -O2 -Wall -Wextra -pedantic -o roteador roteador.c -lm
 *  Executar:
 *     ./roteador                          -> roda os casos de teste
 *     ./roteador rede.txt                 -> desenha a rede e pergunta origem/destino
 *     ./roteador rede.txt R1 R2           -> calcula a rota de R1 ate R2
 *     (acrescente -v no final para ver o passo a passo do Dijkstra)
 *
 *  Formato do arquivo de topologia (linhas com # sao comentarios):
 *     V A                      numero de roteadores e numero de conexoes
 *     origem destino custo     uma linha por conexao (repetida A vezes)
 *  Os roteadores vao de 1 a V e podem ser escritos como 3 ou R3.
 *  Cada conexao vale nos dois sentidos e o custo (latencia, em ms) e >= 0.
 * ============================================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <float.h>
#include <math.h>
#include <time.h>

#define INFINITO      DBL_MAX
#define MAX_VERTICES  1000000
#define CUSTO_MAX     1e9
#define PI            3.14159265358979323846

/* Tela do desenho em ASCII */
#define TELA_L        77
#define TELA_A        25
#define MAX_DESENHO   12      /* acima disso, so a lista de adjacencia */

/* ------------------------------------------------------------------------ */
/* Estruturas de dados                                                      */
/* ------------------------------------------------------------------------ */

/* No da lista de adjacencia (Cap. 14): um vizinho e o custo ate ele. */
typedef struct viz {
    int destino;
    double custo;
    int id;                 /* numero da conexao no arquivo (0..A-1) */
    struct viz *prox;
} Viz;

/* Grafo ponderado (Cap. 22): vetor de listas encadeadas. */
typedef struct {
    int nv;                 /* numero de vertices (roteadores) */
    int na;                 /* numero de arestas (conexoes)    */
    Viz **adj;              /* adj[u] = lista de vizinhos de u */
} Grafo;

/* Min-Heap (Cap. 20) de vertices ordenados pela distancia. */
typedef struct {
    int vertice;
    double dist;
} ItemHeap;

typedef struct {
    ItemHeap *v;            /* filhos de i em 2i+1 e 2i+2             */
    int *pos;               /* pos[u] = indice de u na heap, -1 = fora */
    int tam;
} MinHeap;

/* Resultado do Dijkstra a partir de uma origem. */
typedef struct {
    int origem;
    double *dist;           /* menor latencia ate cada vertice        */
    int *pred;              /* roteador anterior na rota (-1 = nenhum) */
    int *pred_id;           /* conexao usada para chegar (-1 = nenhuma) */
} Rotas;

static void *alocar(size_t n, size_t tam)
{
    void *p = calloc(n, tam);
    if (p == NULL) {
        printf("[ERRO] memoria insuficiente\n");
        exit(1);
    }
    return p;
}

/* ------------------------------------------------------------------------ */
/* Grafo                                                                    */
/* ------------------------------------------------------------------------ */

static Grafo *grafo_criar(int nv)
{
    Grafo *g = (Grafo *)alocar(1, sizeof(Grafo));
    g->nv = nv;
    g->adj = (Viz **)alocar((size_t)nv, sizeof(Viz *));
    return g;
}

static void lista_inserir(Grafo *g, int u, int v, double custo, int id)
{
    Viz *n = (Viz *)alocar(1, sizeof(Viz));
    n->destino = v;
    n->custo = custo;
    n->id = id;
    n->prox = g->adj[u];
    g->adj[u] = n;
}

/* A conexao e bidirecional: entra na lista dos dois roteadores. */
static void grafo_conectar(Grafo *g, int u, int v, double custo)
{
    lista_inserir(g, u, v, custo, g->na);
    lista_inserir(g, v, u, custo, g->na);
    g->na++;
}

static void grafo_liberar(Grafo *g)
{
    int u;
    if (g == NULL) return;
    for (u = 0; u < g->nv; u++) {
        Viz *p = g->adj[u];
        while (p != NULL) {
            Viz *t = p->prox;
            free(p);
            p = t;
        }
    }
    free(g->adj);
    free(g);
}

/* ------------------------------------------------------------------------ */
/* Leitura da topologia (Cap. 10)                                           */
/* ------------------------------------------------------------------------ */

/* Converte "3", "R3" ou "r3" no indice 2. Devolve -1 se for invalido. */
static int ler_roteador(const char *txt, int nv)
{
    char *fim;
    long n;
    if (*txt == 'R' || *txt == 'r') txt++;
    if (*txt < '0' || *txt > '9') return -1;
    n = strtol(txt, &fim, 10);
    if (*fim != '\0' || n < 1 || n > nv) return -1;
    return (int)n - 1;
}

/* Le a proxima linha com conteudo, sem comentarios. Devolve 0 no fim. */
static int proxima_linha(FILE *f, char *lin, int tam, int *num)
{
    while (fgets(lin, tam, f) != NULL) {
        char *p;
        (*num)++;
        if (*num == 1 && strncmp(lin, "\xEF\xBB\xBF", 3) == 0)
            memmove(lin, lin + 3, strlen(lin + 3) + 1);   /* BOM do Bloco de Notas */
        if ((p = strchr(lin, '#')) != NULL) *p = '\0';
        if (lin[strspn(lin, " \t\r\n")] != '\0') return 1;
    }
    return 0;
}

/* Devolve o grafo lido ou NULL (com mensagem) se o arquivo for invalido. */
static Grafo *grafo_ler(const char *nome)
{
    FILE *f = fopen(nome, "r");
    Grafo *g;
    char lin[256], a[32], b[32], c[32], resto[2];
    int num = 0, nv, na, i;

    if (f == NULL) {
        printf("[ERRO] nao foi possivel abrir '%s'\n", nome);
        return NULL;
    }
    if (!proxima_linha(f, lin, sizeof(lin), &num) ||
        sscanf(lin, "%d %d %1s", &nv, &na, resto) != 2 ||
        nv < 1 || nv > MAX_VERTICES || na < 0) {
        printf("[ERRO] linha %d: esperado \"numero_de_vertices numero_de_arestas\"\n", num);
        fclose(f);
        return NULL;
    }

    g = grafo_criar(nv);
    for (i = 0; i < na; i++) {
        int u, v;
        double custo;
        char *fim;

        if (!proxima_linha(f, lin, sizeof(lin), &num)) {
            printf("[ERRO] o arquivo anuncia %d conexoes, mas so tem %d\n", na, i);
            break;
        }
        if (sscanf(lin, "%31s %31s %31s %1s", a, b, c, resto) != 3) {
            printf("[ERRO] linha %d: esperado \"origem destino custo\"\n", num);
            break;
        }
        u = ler_roteador(a, nv);
        v = ler_roteador(b, nv);
        if (u < 0 || v < 0 || u == v) {
            printf("[ERRO] linha %d: conexao %s - %s invalida (roteadores vao de 1 a %d)\n",
                   num, a, b, nv);
            break;
        }
        custo = strtod(c, &fim);
        /* Dijkstra so e correto com custos nao negativos */
        if (*fim != '\0' || !(custo >= 0.0 && custo <= CUSTO_MAX)) {
            printf("[ERRO] linha %d: custo '%s' invalido (deve ser um numero >= 0)\n", num, c);
            break;
        }
        grafo_conectar(g, u, v, custo);
    }
    if (i == na && proxima_linha(f, lin, sizeof(lin), &num)) {
        printf("[ERRO] linha %d: ha mais conexoes do que as %d anunciadas\n", num, na);
        i = -1;
    }
    fclose(f);
    if (i != na) {
        grafo_liberar(g);
        return NULL;
    }
    return g;
}

/* ------------------------------------------------------------------------ */
/* Min-Heap                                                                 */
/* ------------------------------------------------------------------------ */

static MinHeap *heap_criar(int cap)
{
    int i;
    MinHeap *h = (MinHeap *)alocar(1, sizeof(MinHeap));
    h->v = (ItemHeap *)alocar((size_t)cap, sizeof(ItemHeap));
    h->pos = (int *)alocar((size_t)cap, sizeof(int));
    for (i = 0; i < cap; i++) h->pos[i] = -1;
    return h;
}

static void heap_liberar(MinHeap *h)
{
    free(h->v);
    free(h->pos);
    free(h);
}

static void heap_trocar(MinHeap *h, int i, int j)
{
    ItemHeap t = h->v[i];
    h->v[i] = h->v[j];
    h->v[j] = t;
    h->pos[h->v[i].vertice] = i;
    h->pos[h->v[j].vertice] = j;
}

static void heap_subir(MinHeap *h, int i)
{
    while (i > 0 && h->v[i].dist < h->v[(i - 1) / 2].dist) {
        heap_trocar(h, i, (i - 1) / 2);
        i = (i - 1) / 2;
    }
}

static void heap_descer(MinHeap *h, int i)
{
    for (;;) {
        int esq = 2 * i + 1, dir = 2 * i + 2, menor = i;
        if (esq < h->tam && h->v[esq].dist < h->v[menor].dist) menor = esq;
        if (dir < h->tam && h->v[dir].dist < h->v[menor].dist) menor = dir;
        if (menor == i) return;
        heap_trocar(h, i, menor);
        i = menor;
    }
}

/* Insere um vertice que ainda nao esta na heap: O(log n). */
static void insert(MinHeap *h, int vertice, double dist)
{
    int i = h->tam++;
    h->v[i].vertice = vertice;
    h->v[i].dist = dist;
    h->pos[vertice] = i;
    heap_subir(h, i);
}

/* Remove e devolve o vertice de menor distancia: O(log n). */
static ItemHeap extract_min(MinHeap *h)
{
    ItemHeap min = h->v[0];
    heap_trocar(h, 0, h->tam - 1);
    h->tam--;
    h->pos[min.vertice] = -1;
    heap_descer(h, 0);
    return min;
}

/* Diminui a distancia de um vertice que ja esta na heap: O(log n). */
static void decrease_key(MinHeap *h, int vertice, double dist)
{
    int i = h->pos[vertice];
    h->v[i].dist = dist;
    heap_subir(h, i);
}

/* ------------------------------------------------------------------------ */
/* Algoritmo de Dijkstra                                                    */
/* ------------------------------------------------------------------------ */

static Rotas *dijkstra(const Grafo *g, int origem, int passos)
{
    Rotas *r = (Rotas *)alocar(1, sizeof(Rotas));
    MinHeap *h = heap_criar(g->nv);
    int u, n = 1;

    r->origem = origem;
    r->dist = (double *)alocar((size_t)g->nv, sizeof(double));
    r->pred = (int *)alocar((size_t)g->nv, sizeof(int));
    r->pred_id = (int *)alocar((size_t)g->nv, sizeof(int));
    for (u = 0; u < g->nv; u++) {
        r->dist[u] = INFINITO;
        r->pred[u] = -1;
        r->pred_id[u] = -1;
    }
    r->dist[origem] = 0.0;
    insert(h, origem, 0.0);

    if (passos) printf("\n  Passo a passo do Dijkstra:\n");
    while (h->tam > 0) {
        ItemHeap m = extract_min(h);      /* escolha gulosa: o mais proximo */
        const Viz *p;
        u = m.vertice;
        if (passos) printf("    %2d) extract_min -> R%d (distancia %.10g)\n", n++, u + 1, m.dist);

        for (p = g->adj[u]; p != NULL; p = p->prox) {
            int v = p->destino;
            double nova = r->dist[u] + p->custo;
            if (nova < r->dist[v]) {      /* relaxamento da aresta (u, v) */
                if (passos) {
                    printf("        R%d: ", v + 1);
                    if (r->dist[v] == INFINITO) printf("inf");
                    else printf("%.10g", r->dist[v]);
                    printf(" -> %.10g via R%d\n", nova, u + 1);
                }
                if (r->dist[v] == INFINITO) insert(h, v, nova);
                else decrease_key(h, v, nova);
                r->dist[v] = nova;
                r->pred[v] = u;
                r->pred_id[v] = p->id;
            }
        }
    }
    heap_liberar(h);
    return r;
}

static void rotas_liberar(Rotas *r)
{
    free(r->dist);
    free(r->pred);
    free(r->pred_id);
    free(r);
}

/* Monta a rota origem..destino em 'rota' (vetor com nv posicoes) seguindo os
 * predecessores. Devolve o numero de roteadores, ou 0 se nao ha caminho. */
static int montar_rota(const Rotas *r, int destino, int *rota)
{
    int n = 0, i, v;
    if (r->dist[destino] == INFINITO) return 0;
    for (v = destino; v != -1; v = r->pred[v]) rota[n++] = v;
    for (i = 0; i < n / 2; i++) {         /* estava do destino para a origem */
        int t = rota[i];
        rota[i] = rota[n - 1 - i];
        rota[n - 1 - i] = t;
    }
    return n;
}

/* ------------------------------------------------------------------------ */
/* Visualizacao                                                             */
/* ------------------------------------------------------------------------ */

static void imprimir_adjacencia(const Grafo *g)
{
    int u;
    printf("\n  Listas de adjacencia (vizinho, custo em ms):\n");
    for (u = 0; u < g->nv; u++) {
        const Viz *p;
        printf("    R%-3d", u + 1);
        for (p = g->adj[u]; p != NULL; p = p->prox)
            printf(" -> (R%d, %.10g)", p->destino + 1, p->custo);
        printf(" -> NULL\n");
    }
}

/* Escolhe onde escrever o custo da conexao (x0,y0)-(x1,y1): testa varios
 * pontos da linha e fica com o que cobre menos coisas ja desenhadas. */
static void escrever_custo(char tela[TELA_A][TELA_L + 1], char uso[TELA_A][TELA_L],
                           int x0, int y0, int x1, int y1, double custo)
{
    static const double pontos[] = {0.5, 0.42, 0.58, 0.34, 0.66, 0.27, 0.73};
    char txt[32];
    int n, k, i, melhor = 1 << 30, mx = 0, my = 0;

    sprintf(txt, " %.6g ", custo);
    n = (int)strlen(txt);
    for (k = 0; k < 7; k++) {
        int x = (int)floor(x0 + (x1 - x0) * pontos[k] + 0.5) - n / 2;
        int y = (int)floor(y0 + (y1 - y0) * pontos[k] + 0.5);
        int nota = 0;
        if (x < 0 || x + n > TELA_L) continue;
        for (i = 0; i < n; i++) {
            if (uso[y][x + i] == 9) nota += 100;       /* outro texto    */
            else if (uso[y][x + i] > 1) nota += 1;     /* cruzamento     */
        }
        if (nota < melhor) { melhor = nota; mx = x; my = y; }
    }
    for (i = 0; i < n; i++) {
        tela[my][mx + i] = txt[i];
        uso[my][mx + i] = 9;
    }
}

/* Desenha a rede: roteadores numa elipse, conexoes como linhas de '.', e as
 * conexoes da rota (na_rota[id] != 0) como linhas de '#'. */
static void desenhar_topologia(const Grafo *g, const char *na_rota)
{
    char tela[TELA_A][TELA_L + 1], uso[TELA_A][TELA_L];
    int px[MAX_DESENHO], py[MAX_DESENHO];
    int u, y, camada;
    const Viz *p;

    if (g->nv > MAX_DESENHO) {
        printf("\n  (rede com %d roteadores: desenho so ate %d; veja as listas de adjacencia)\n",
               g->nv, MAX_DESENHO);
        return;
    }
    for (y = 0; y < TELA_A; y++) {
        memset(tela[y], ' ', TELA_L);
        tela[y][TELA_L] = '\0';
    }
    memset(uso, 0, sizeof(uso));

    for (u = 0; u < g->nv; u++) {         /* R1 a esquerda, sentido horario */
        double ang = PI - 2.0 * PI * u / g->nv;
        char nome[16];
        int i, n;
        px[u] = (int)floor(TELA_L / 2 + 34 * cos(ang) + 0.5);
        py[u] = (int)floor(TELA_A / 2 - 11 * sin(ang) + 0.5);
        n = sprintf(nome, "[R%d]", u + 1);
        for (i = 0; i < n; i++) uso[py[u]][px[u] - n / 2 + i] = 9;
    }

    /* camada 0: conexoes comuns; camada 1: rota, por cima */
    for (camada = 0; camada < 2; camada++)
        for (u = 0; u < g->nv; u++)
            for (p = g->adj[u]; p != NULL; p = p->prox) {
                int v = p->destino, i, n, dx, dy;
                int marcada = na_rota != NULL && na_rota[p->id];
                if (u > v || marcada != camada) continue;
                dx = px[v] - px[u];
                dy = py[v] - py[u];
                n = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
                for (i = 0; i <= n; i++) {
                    int x = (int)floor(px[u] + (double)dx * i / n + 0.5);
                    y = (int)floor(py[u] + (double)dy * i / n + 0.5);
                    if (abs(dx) > abs(dy) && i % 2 && !marcada) continue;
                    tela[y][x] = marcada ? '#' : '.';
                    if (uso[y][x] < 8) uso[y][x]++;
                }
            }
    for (u = 0; u < g->nv; u++)
        for (p = g->adj[u]; p != NULL; p = p->prox)
            if (u < p->destino)
                escrever_custo(tela, uso, px[u], py[u], px[p->destino], py[p->destino], p->custo);
    for (u = 0; u < g->nv; u++) {
        char nome[16];
        int n = sprintf(nome, "[R%d]", u + 1);
        memcpy(&tela[py[u]][px[u] - n / 2], nome, (size_t)n);
    }

    printf("\n  Topologia: %d roteadores, %d conexoes", g->nv, g->na);
    printf(na_rota != NULL ? "   (### = rota escolhida)\n" : "\n");
    for (y = 0; y < TELA_A; y++) {
        int fim = TELA_L;
        while (fim > 0 && tela[y][fim - 1] == ' ') fim--;
        if (fim > 0) printf("  %.*s\n", fim, tela[y]);
        else if (y > 0 && y < TELA_A - 1) printf("\n");
    }
}

static void imprimir_tabela(const Grafo *g, const Rotas *r)
{
    int v;
    printf("\n  Tabela de distancias a partir de R%d:\n", r->origem + 1);
    printf("    roteador   distancia   predecessor\n");
    for (v = 0; v < g->nv; v++) {
        printf("    R%-8d", v + 1);
        if (r->dist[v] == INFINITO) printf("%11s", "inf");
        else printf("%11.10g", r->dist[v]);
        if (r->pred[v] >= 0) printf("   R%d\n", r->pred[v] + 1);
        else printf("   -\n");
    }
}

/* Mostra desenho, rota salto a salto e custo total. Devolve 1 se ha rota. */
static int imprimir_rota(const Grafo *g, const Rotas *r, int destino)
{
    int *rota = (int *)alocar((size_t)g->nv, sizeof(int));
    char *na_rota = (char *)alocar((size_t)g->na + 1, 1);
    int n = montar_rota(r, destino, rota), i;

    printf("\n  Calculando rota R%d -> R%d\n", r->origem + 1, destino + 1);
    if (n == 0) {
        printf("  SEM ROTA: R%d e inalcancavel a partir de R%d (rede desconexa).\n",
               destino + 1, r->origem + 1);
    } else {
        for (i = 1; i < n; i++) na_rota[r->pred_id[rota[i]]] = 1;
        desenhar_topologia(g, na_rota);
        printf("\n  Rota encontrada: ");
        for (i = 0; i < n; i++) printf("%sR%d", i ? " -> " : "", rota[i] + 1);
        printf("\n");
        for (i = 1; i < n; i++)
            printf("    salto %d: R%d -> R%d   latencia %.10g ms   (acumulado %.10g ms)\n", i,
                   rota[i - 1] + 1, rota[i] + 1,
                   r->dist[rota[i]] - r->dist[rota[i - 1]], r->dist[rota[i]]);
        printf("  Latencia total: %.10g ms (%d saltos)\n", r->dist[destino], n - 1);
    }
    free(rota);
    free(na_rota);
    return n > 0;
}

/* ------------------------------------------------------------------------ */
/* Casos de teste                                                           */
/* ------------------------------------------------------------------------ */

#define ARQ_TESTE "tmp_topologia.txt"

static int total_ok = 0, total_falhas = 0;

static void verificar(int condicao, const char *descricao)
{
    printf("  %s %s\n", condicao ? "[OK]   " : "[FALHA]", descricao);
    if (condicao) total_ok++;
    else total_falhas++;
}

static void titulo(const char *t)
{
    printf("\n============================================================\n");
    printf(" %s\n", t);
    printf("============================================================\n");
}

/* Grava o texto num arquivo temporario e o le de volta como topologia. */
static Grafo *grafo_de_texto(const char *texto)
{
    FILE *f = fopen(ARQ_TESTE, "w");
    Grafo *g;
    if (f == NULL) {
        printf("[ERRO] nao foi possivel criar '%s'\n", ARQ_TESTE);
        exit(1);
    }
    fputs(texto, f);
    fclose(f);
    g = grafo_ler(ARQ_TESTE);
    remove(ARQ_TESTE);
    return g;
}

/* Le uma topologia de teste que precisa ser valida. */
static Grafo *grafo_teste(const char *texto)
{
    Grafo *g = grafo_de_texto(texto);
    verificar(g != NULL, "topologia lida do arquivo");
    if (g == NULL) exit(1);
    return g;
}

/* Confere se a rota ate 'destino' e exatamente 'esperada' (n roteadores, base 1). */
static int rota_igual(const Grafo *g, const Rotas *r, int destino, const int *esperada, int n)
{
    int *rota = (int *)alocar((size_t)g->nv, sizeof(int));
    int i, ok = montar_rota(r, destino, rota) == n;
    for (i = 0; ok && i < n; i++) ok = rota[i] == esperada[i] - 1;
    free(rota);
    return ok;
}

static int grau(const Grafo *g, int u)
{
    int n = 0;
    const Viz *p;
    for (p = g->adj[u]; p != NULL; p = p->prox) n++;
    return n;
}

static void caso_direto_indireto(void)
{
    static const int esperada[] = {1, 3, 5, 2};
    Grafo *g;
    Rotas *r;

    titulo("CASO 1: CAMINHO MINIMO x CONEXAO DIRETA");
    g = grafo_teste("6 9\n"
                    "R1 R2 40\nR1 R3 5\nR1 R4 10\nR3 R4 3\nR3 R5 7\n"
                    "R4 R5 9\nR4 R6 8\nR5 R2 6\nR6 R2 12\n");
    imprimir_adjacencia(g);
    desenhar_topologia(g, NULL);
    r = dijkstra(g, 0, 1);
    imprimir_tabela(g, r);
    imprimir_rota(g, r, 1);
    printf("\n");
    verificar(r->dist[1] == 18.0, "custo total 18 ms, menor que os 40 ms da conexao direta");
    verificar(rota_igual(g, r, 1, esperada, 4), "rota escolhida: R1 -> R3 -> R5 -> R2");
    verificar(r->dist[3] == 8.0 && r->pred[3] == 2,
              "R4 melhorou de 10 para 8 ms passando por R3 (decrease_key)");
    rotas_liberar(r);
    grafo_liberar(g);
}

static void caso_desconexo(void)
{
    Grafo *g;
    Rotas *r;

    titulo("CASO 2: REDE DESCONEXA (NO INALCANCAVEL)");
    g = grafo_teste("7 5\nR1 R2 4\nR2 R3 6\nR1 R3 15\nR4 R5 3\nR5 R6 2\n");
    desenhar_topologia(g, NULL);
    r = dijkstra(g, 0, 0);
    imprimir_tabela(g, r);
    verificar(!imprimir_rota(g, r, 4), "R1 -> R5: sem rota (outro componente)");
    verificar(!imprimir_rota(g, r, 6), "R1 -> R7: sem rota (roteador isolado)");
    verificar(r->dist[2] == 10.0, "dentro do componente a rota continua certa (R1 -> R3 = 10)");
    rotas_liberar(r);
    r = dijkstra(g, 3, 0);
    verificar(r->dist[5] == 5.0 && r->dist[0] == INFINITO,
              "a partir de R4: R6 custa 5 ms e R1 e inalcancavel");
    rotas_liberar(r);
    grafo_liberar(g);
}

static void caso_linear(void)
{
    static const int ida[] = {1, 2, 3, 4}, volta[] = {4, 3, 2, 1};
    Grafo *g;
    Rotas *r;

    titulo("CASO 3: REDE LINEAR (A=R1 <-> B=R2 <-> C=R3 <-> D=R4)");
    g = grafo_teste("4 3\nR1 R2 5\nR2 R3 3\nR3 R4 7\n");
    imprimir_adjacencia(g);
    r = dijkstra(g, 0, 1);
    imprimir_rota(g, r, 3);
    printf("\n");
    verificar(grau(g, 0) == 1 && grau(g, 1) == 2 && grau(g, 2) == 2 && grau(g, 3) == 1,
              "grafo integro: pontas com 1 vizinho, meio com 2");
    verificar(rota_igual(g, r, 3, ida, 4) && r->dist[3] == 15.0, "ida A -> D passa por todos: 15 ms");
    rotas_liberar(r);
    r = dijkstra(g, 3, 0);
    verificar(rota_igual(g, r, 0, volta, 4) && r->dist[0] == 15.0, "volta D -> A: mesma latencia");
    rotas_liberar(r);
    grafo_liberar(g);
}

/* Gerador proprio (xorshift32): nao depende do RAND_MAX do compilador. */
static unsigned long semente = 2463534242UL;
static int aleatorio(int n)
{
    semente ^= (semente << 13) & 0xFFFFFFFFUL;
    semente ^= semente >> 17;
    semente ^= (semente << 5) & 0xFFFFFFFFUL;
    return (int)(semente % (unsigned long)n);
}

static void caso_heap(void)
{
    enum { N = 1000 };
    MinHeap *h = heap_criar(N);
    double anterior = -1.0;
    int i, ordenada = 1, n = 0;

    titulo("EXTRA: MIN-HEAP ISOLADA");
    for (i = 0; i < N; i++) insert(h, i, 1000 + aleatorio(100000));
    for (i = 0; i < N; i += 3) decrease_key(h, i, aleatorio(1000));
    while (h->tam > 0) {
        ItemHeap m = extract_min(h);
        if (m.dist < anterior) ordenada = 0;
        anterior = m.dist;
        n++;
    }
    verificar(ordenada && n == N,
              "1000 insert + 334 decrease_key: extract_min devolve tudo em ordem crescente");
    heap_liberar(h);
}

/* Bellman-Ford simples, usado so para conferir o Dijkstra de forma independente. */
static void bellman_ford(const Grafo *g, int origem, double *dist)
{
    int u, mudou = 1;
    for (u = 0; u < g->nv; u++) dist[u] = INFINITO;
    dist[origem] = 0.0;
    while (mudou) {
        mudou = 0;
        for (u = 0; u < g->nv; u++) {
            const Viz *p;
            if (dist[u] == INFINITO) continue;
            for (p = g->adj[u]; p != NULL; p = p->prox)
                if (dist[u] + p->custo < dist[p->destino]) {
                    dist[p->destino] = dist[u] + p->custo;
                    mudou = 1;
                }
        }
    }
}

static void caso_aleatorio(void)
{
    int t, iguais = 1, inalcancaveis = 0, destinos = 0;

    titulo("EXTRA: CONFERENCIA COM BELLMAN-FORD");
    for (t = 0; t < 500; t++) {
        int nv = 2 + aleatorio(40), na = aleatorio(2 * nv), i;
        Grafo *g = grafo_criar(nv);
        double *bf = (double *)alocar((size_t)nv, sizeof(double));
        Rotas *r;
        for (i = 0; i < na; i++) {
            int u = aleatorio(nv), v = aleatorio(nv);
            if (u != v) grafo_conectar(g, u, v, aleatorio(100));
        }
        r = dijkstra(g, 0, 0);
        bellman_ford(g, 0, bf);
        for (i = 0; i < nv; i++) {
            if (r->dist[i] != bf[i]) iguais = 0;
            if (bf[i] == INFINITO) inalcancaveis++;
            destinos++;
        }
        rotas_liberar(r);
        free(bf);
        grafo_liberar(g);
    }
    printf("  500 redes aleatorias, %d destinos conferidos (%d inalcancaveis)\n",
           destinos, inalcancaveis);
    verificar(iguais, "Dijkstra e Bellman-Ford deram a mesma distancia em todos os destinos");
}

static void caso_erros(void)
{
    Grafo *g;
    Rotas *r;

    titulo("EXTRA: CASOS ESPECIAIS E ENTRADAS INVALIDAS");
    g = grafo_teste("# comentario\n3 3\n1 2 4.5   # numero sem R\nR2 R3 0.5\nr1 r2 2\n");
    r = dijkstra(g, 0, 0);
    verificar(r->dist[0] == 0.0 && r->pred[0] == -1, "origem igual ao destino: custo 0");
    verificar(r->dist[2] == 2.5, "duas conexoes entre R1 e R2: usa a mais barata (custo decimal)");
    rotas_liberar(r);
    grafo_liberar(g);

    verificar(grafo_ler("nao_existe.txt") == NULL, "arquivo inexistente e recusado");
    verificar(grafo_de_texto("2 1\nR1 R2 -5\n") == NULL, "custo negativo e recusado");
    verificar(grafo_de_texto("2 1\nR1 R9 5\n") == NULL, "roteador fora da faixa e recusado");
    verificar(grafo_de_texto("3 2\nR1 R2 5\n") == NULL, "arquivo com conexoes faltando e recusado");
    verificar(grafo_de_texto("abc\n") == NULL, "cabecalho invalido e recusado");
}

static void medir_desempenho(void)
{
    int nv;
    titulo("DESEMPENHO (redes aleatorias com 4 conexoes por roteador)");
    printf("    roteadores   conexoes   tempo medio do Dijkstra\n");
    for (nv = 1000; nv <= 100000; nv *= 10) {
        Grafo *g = grafo_criar(nv);
        int i, reps = 1000000 / nv;
        clock_t t0;
        double ms;
        for (i = 1; i < nv; i++) grafo_conectar(g, i, aleatorio(i), 1 + aleatorio(100));
        while (g->na < 4 * nv) {
            int u = aleatorio(nv), v = aleatorio(nv);
            if (u != v) grafo_conectar(g, u, v, 1 + aleatorio(100));
        }
        t0 = clock();
        for (i = 0; i < reps; i++) rotas_liberar(dijkstra(g, i, 0));
        ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC / reps;
        printf("    %10d %10d   %10.3f ms\n", nv, g->na, ms);
        grafo_liberar(g);
    }
}

static int rodar_testes(void)
{
    printf("############################################################\n");
    printf(" PROJETO 5 - ROTEADOR DE PACOTES (DIJKSTRA): TESTES\n");
    printf("############################################################\n");
    caso_direto_indireto();
    caso_desconexo();
    caso_linear();
    caso_heap();
    caso_aleatorio();
    caso_erros();
    medir_desempenho();
    printf("\n============================================================\n");
    printf(" RESULTADO: %d OK, %d falhas\n", total_ok, total_falhas);
    printf("============================================================\n");
    return total_falhas == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------------ */

/* Calcula e mostra uma rota. Devolve 0 = ok, 1 = roteador invalido, 2 = sem rota. */
static int rotear(const Grafo *g, const char *de, const char *para, int passos)
{
    int o = ler_roteador(de, g->nv), d = ler_roteador(para, g->nv), achou;
    Rotas *r;
    if (o < 0 || d < 0) {
        printf("[ERRO] roteador '%s' nao existe (use de R1 a R%d)\n", o < 0 ? de : para, g->nv);
        return 1;
    }
    r = dijkstra(g, o, passos);
    if (g->nv <= 50) imprimir_tabela(g, r);
    achou = imprimir_rota(g, r, d);
    rotas_liberar(r);
    return achou ? 0 : 2;
}

int main(int argc, char *argv[])
{
    Grafo *g;
    int passos = 0, ret = 0;

    if (argc == 1) return rodar_testes();
    if (strcmp(argv[argc - 1], "-v") == 0) {
        passos = 1;
        argc--;
    }
    if (argc != 2 && argc != 4) {
        printf("Uso:\n");
        printf("  roteador                          roda os casos de teste\n");
        printf("  roteador rede.txt                 pergunta origem e destino\n");
        printf("  roteador rede.txt R1 R2           calcula a rota de R1 ate R2\n");
        printf("  (acrescente -v para ver o passo a passo)\n");
        return 1;
    }
    if ((g = grafo_ler(argv[1])) == NULL) return 1;
    if (g->nv <= 50) imprimir_adjacencia(g);

    if (argc == 4) {
        ret = rotear(g, argv[2], argv[3], passos);
    } else {
        char de[32], para[32];
        desenhar_topologia(g, NULL);
        for (;;) {
            printf("\n  Origem (ou 0 para sair): ");
            fflush(stdout);
            if (scanf("%31s", de) != 1 || strcmp(de, "0") == 0) break;
            printf("  Destino: ");
            fflush(stdout);
            if (scanf("%31s", para) != 1) break;
            rotear(g, de, para, passos);
        }
        printf("\n");
    }
    grafo_liberar(g);
    return ret;
}
