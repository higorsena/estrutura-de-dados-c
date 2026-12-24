/*
 * alocador.h
 * Mini-biblioteca de gerenciamento de heap (meu_malloc / meu_free).
 *
 * Estrutura de dados: Lista Encadeada Implicita sobre um bloco continuo de memoria.
 * Politica de busca:  First-Fit.
 * Liberacao:          coalescencia automatica com os vizinhos (anterior e proximo).
 */
#ifndef ALOCADOR_H
#define ALOCADOR_H

#include <stddef.h>

/* Tamanho total do "heap" simulado (1024 * 1024 bytes = 1 MB). */
#define TAMANHO_HEAP (1024 * 1024)

/* Alinhamento de todos os blocos (em bytes). */
#define ALINHAMENTO 8

/* Inicializa o heap: um unico bloco livre ocupando toda a memoria.
 * Chamada automaticamente pelo primeiro meu_malloc, mas pode ser usada
 * para "reiniciar" o heap (ex.: entre casos de teste). */
void heap_inicializar(void);

/* Aloca 'size' bytes. Retorna ponteiro para a area de dados ou NULL
 * se nao houver bloco livre continuo grande o suficiente. */
void *meu_malloc(size_t size);

/* Libera um bloco previamente retornado por meu_malloc.
 * meu_free(NULL) nao faz nada. Ponteiros invalidos ou liberacao dupla
 * sao detectados e ignorados (com mensagem de aviso). */
void meu_free(void *ptr);

/* Desenha o estado atual do heap: endereco, tamanho e estado de cada bloco. */
void heap_dump(void);

/* Funcoes auxiliares para os testes. */
size_t heap_num_blocos(void);       /* quantidade total de blocos       */
size_t heap_num_blocos_livres(void);/* quantidade de blocos livres      */
size_t heap_maior_livre(void);      /* maior area de dados livre (bytes)*/
size_t heap_tamanho_bloco(void *ptr);/* tamanho util do bloco de 'ptr'  */

#endif
