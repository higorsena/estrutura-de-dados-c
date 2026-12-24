#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

#define REPETICOES_MINIMAS 1000U
#define REPETICOES_MAXIMAS 1000000U
#define TEMPO_MINIMO_MEDICAO 0.02

typedef enum {
    AUSENTE,
    INICIO,
    MEIO,
    FIM
} Cenario;

typedef struct {
    int indice;
    uint64_t comparacoes;
} ResultadoBusca;

typedef struct {
    double tempo_medio_us;
    double comparacoes_medias;
    unsigned int repeticoes;
    int indice;
} Metricas;

typedef ResultadoBusca (*FuncaoBusca)(const int *, size_t, int);

static const char *nomes_cenarios[] = {
    "Ausente",
    "Inicio",
    "Meio",
    "Fim"
};

// Guarda um resumo dos resultados para que as buscas nao sejam descartadas
// pelo compilador durante a otimizacao.
static volatile uint64_t controle = 0;

static int criar_diretorio(const char *nome) {
#ifdef _WIN32
    if (_mkdir(nome) == 0) return 1;
#else
    if (mkdir(nome, 0777) == 0) return 1;
#endif
    return errno == EEXIST;
}

// No Windows, RAND_MAX vale apenas 32767. Combinando duas chamadas de rand()
// obtemos numeros espalhados de 0 a 999.999.999 em qualquer sistema.
static int aleatorio_ate_1bilhao(void) {
    unsigned long long alto = (unsigned long long)rand();
    unsigned long long baixo = (unsigned long long)rand();
    unsigned long long valor = alto * ((unsigned long long)RAND_MAX + 1ULL) + baixo;
    return (int)(valor % 1000000000ULL);
}

static int gerar_arquivo(const char *caminho, size_t n, Cenario cenario) {
    FILE *arquivo = fopen(caminho, "w");
    if (arquivo == NULL) return 0;

    // A primeira linha registra o tamanho do vetor e a chave procurada.
    // -1 representa uma chave ausente; INT_MAX marca a chave presente.
    int chave = cenario == AUSENTE ? -1 : INT_MAX;
    size_t posicao = 0;

    if (cenario == MEIO) posicao = n / 2;
    if (cenario == FIM) posicao = n - 1;

    if (fprintf(arquivo, "%lu %d\n", (unsigned long)n, chave) < 0) {
        fclose(arquivo);
        return 0;
    }

    for (size_t i = 0; i < n; i++) {
        // Os valores aleatorios ficam abaixo de INT_MAX, evitando
        // ocorrencias extras da chave nos cenarios de teste.
        int valor = cenario != AUSENTE && i == posicao
                        ? INT_MAX
                        : aleatorio_ate_1bilhao();

        if (fprintf(arquivo, "%d\n", valor) < 0) {
            fclose(arquivo);
            return 0;
        }
    }

    return fclose(arquivo) == 0;
}

static int *ler_arquivo(const char *caminho, size_t *n, int *chave) {
    FILE *arquivo = fopen(caminho, "r");
    if (arquivo == NULL) return NULL;

    // %lu (e nao %zu) para funcionar tambem com o MinGW antigo do Windows.
    unsigned long n_lido = 0;
    if (fscanf(arquivo, "%lu %d", &n_lido, chave) != 2 ||
        n_lido == 0 || n_lido > SIZE_MAX / sizeof(int)) {
        fclose(arquivo);
        return NULL;
    }
    *n = (size_t)n_lido;

    int *vetor = malloc(*n * sizeof(int));
    if (vetor == NULL) {
        fclose(arquivo);
        return NULL;
    }

    for (size_t i = 0; i < *n; i++) {
        if (fscanf(arquivo, "%d", &vetor[i]) != 1) {
            free(vetor);
            fclose(arquivo);
            return NULL;
        }
    }

    fclose(arquivo);
    return vetor;
}

static int comparar_inteiros(const void *a, const void *b) {
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);
}

static ResultadoBusca busca_linear(const int *vetor, size_t n, int chave) {
    ResultadoBusca resultado = {-1, 0};

    for (size_t i = 0; i < n; i++) {
        resultado.comparacoes++;

        if (vetor[i] == chave) {
            resultado.indice = (int)i;
            break;
        }
    }

    return resultado;
}

static ResultadoBusca busca_binaria(const int *vetor, size_t n, int chave) {
    ResultadoBusca resultado = {-1, 0};
    size_t esquerda = 0;
    size_t direita = n;

    // O intervalo vai de esquerda (incluida) ate direita (excluida).
    // A cada comparacao, descartamos metade dos elementos restantes.
    while (esquerda < direita) {
        size_t meio = esquerda + (direita - esquerda) / 2;
        resultado.comparacoes++;

        if (vetor[meio] == chave) {
            resultado.indice = (int)meio;
            break;
        }

        if (vetor[meio] < chave) {
            esquerda = meio + 1;
        } else {
            direita = meio;
        }
    }

    return resultado;
}

static Metricas medir_busca(FuncaoBusca funcao, const int *vetor, size_t n, int chave) {
    Metricas metricas = {0};
    volatile int chave_observavel = chave;
    unsigned int repeticoes = REPETICOES_MINIMAS;

    // Buscas muito rapidas podem ter tempo arredondado para zero pelo clock().
    // Por isso, aumentamos as repeticoes ate acumular tempo suficiente.
    for (;;) {
        uint64_t total_comparacoes = 0;
        uint64_t total_indices = 0;
        int ultimo_indice = -1;
        clock_t inicio = clock();

        if (inicio == (clock_t)-1) {
            fprintf(stderr, "Erro ao iniciar a medicao.\n");
            exit(EXIT_FAILURE);
        }

        for (unsigned int i = 0; i < repeticoes; i++) {
            ResultadoBusca resultado = funcao(vetor, n, chave_observavel);
            total_comparacoes += resultado.comparacoes;
            total_indices += (uint64_t)(resultado.indice + 1);
            ultimo_indice = resultado.indice;
        }

        clock_t fim = clock();
        if (fim == (clock_t)-1) {
            fprintf(stderr, "Erro ao finalizar a medicao.\n");
            exit(EXIT_FAILURE);
        }

        controle += total_indices + total_comparacoes;

        double duracao = (double)(fim - inicio) / CLOCKS_PER_SEC;
        metricas.tempo_medio_us = duracao * 1000000.0 / repeticoes;
        metricas.comparacoes_medias = (double)total_comparacoes / repeticoes;
        metricas.repeticoes = repeticoes;
        metricas.indice = ultimo_indice;

        if (duracao >= TEMPO_MINIMO_MEDICAO || repeticoes >= REPETICOES_MAXIMAS) {
            break;
        }

        repeticoes *= 10;
    }

    return metricas;
}

static void imprimir_cabecalho(void) {
    printf("\nCOMPARACAO DE BUSCAS - TEMPO MEDIO DE CPU POR BUSCA (MICROSSEGUNDOS)\n");
    printf("%10s %-9s %14s %12s %14s %12s %11s %11s\n",
           "N", "Caso", "Linear(us)", "Comp(L)",
           "Binaria(us)", "Comp(B)", "Reps(L)", "Reps(B)");
    printf("--------------------------------------------------------------------------------------------------------------\n");
}

static int executar_teste(size_t tamanho_esperado, Cenario cenario, FILE *csv) {
    char caminho[128];
    snprintf(caminho, sizeof(caminho), "dados/dados_%lu_%s.txt",
             (unsigned long)tamanho_esperado, nomes_cenarios[cenario]);

    if (!gerar_arquivo(caminho, tamanho_esperado, cenario)) {
        fprintf(stderr, "Erro ao gerar %s\n", caminho);
        return 0;
    }

    size_t n = 0;
    int chave = 0;
    int *vetor = ler_arquivo(caminho, &n, &chave);

    if (vetor == NULL || n != tamanho_esperado) {
        fprintf(stderr, "Erro ao ler %s\n", caminho);
        free(vetor);
        return 0;
    }

    int *ordenado = malloc(n * sizeof(int));
    if (ordenado == NULL) {
        fprintf(stderr, "Memoria insuficiente para %lu elementos\n", (unsigned long)n);
        free(vetor);
        return 0;
    }

    // Preserva a ordem original para a busca linear e usa a copia ordenada
    // apenas na busca binaria. A ordenacao nao entra na medicao de tempo.
    memcpy(ordenado, vetor, n * sizeof(int));
    qsort(ordenado, n, sizeof(int), comparar_inteiros);

    ResultadoBusca linear = busca_linear(vetor, n, chave);
    ResultadoBusca binaria = busca_binaria(ordenado, n, chave);
    int deve_existir = cenario != AUSENTE;

    // Confere o resultado antes de registrar os tempos do experimento.
    if ((linear.indice >= 0) != deve_existir ||
        (binaria.indice >= 0) != deve_existir ||
        (cenario == INICIO && linear.indice != 0)) {
        fprintf(stderr, "Falha de validacao: n=%lu, cenario=%s\n",
                (unsigned long)n, nomes_cenarios[cenario]);
        free(ordenado);
        free(vetor);
        return 0;
    }

    Metricas m_linear = medir_busca(busca_linear, vetor, n, chave);
    Metricas m_binaria = medir_busca(busca_binaria, ordenado, n, chave);

    printf("%10lu %-9s %14.6f %12.0f %14.6f %12.0f %11u %11u\n",
           (unsigned long)n, nomes_cenarios[cenario], m_linear.tempo_medio_us,
           m_linear.comparacoes_medias, m_binaria.tempo_medio_us,
           m_binaria.comparacoes_medias, m_linear.repeticoes, m_binaria.repeticoes);

    fprintf(csv, "%lu,%s,%.9f,%.0f,%.9f,%.0f,%u,%u\n",
            (unsigned long)n, nomes_cenarios[cenario], m_linear.tempo_medio_us,
            m_linear.comparacoes_medias, m_binaria.tempo_medio_us,
            m_binaria.comparacoes_medias, m_linear.repeticoes, m_binaria.repeticoes);

    free(ordenado);
    free(vetor);
    return 1;
}

int main(void) {
    const size_t tamanhos[] = {1000, 10000, 100000, 1000000};
    const Cenario cenarios[] = {AUSENTE, INICIO, MEIO, FIM};
    const size_t quantidade_tamanhos = sizeof(tamanhos) / sizeof(tamanhos[0]);
    const size_t quantidade_cenarios = sizeof(cenarios) / sizeof(cenarios[0]);

    // Semente fixa: executando novamente, os arquivos gerados sao os mesmos.
    srand(42);

    if (!criar_diretorio("dados")) {
        perror("Nao foi possivel criar o diretorio dados");
        return EXIT_FAILURE;
    }

    FILE *csv = fopen("resultados.csv", "w");
    if (csv == NULL) {
        perror("Nao foi possivel criar resultados.csv");
        return EXIT_FAILURE;
    }

    fprintf(csv, "n,cenario,linear_tempo_medio_us,linear_comparacoes_medias,binaria_tempo_medio_us,binaria_comparacoes_medias,repeticoes_linear,repeticoes_binaria\n");
    imprimir_cabecalho();

    for (size_t t = 0; t < quantidade_tamanhos; t++) {
        for (size_t c = 0; c < quantidade_cenarios; c++) {
            if (!executar_teste(tamanhos[t], cenarios[c], csv)) {
                fclose(csv);
                return EXIT_FAILURE;
            }
        }
    }

    fclose(csv);
    printf("\nArquivos de entrada: diretorio dados/\n");
    printf("Resultados para graficos e relatorio: resultados.csv\n");
    return EXIT_SUCCESS;
}
