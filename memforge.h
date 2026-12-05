/* ============================================================
   memforge — alocador de arena com lista implícita e boundary tags.

   API mínima estilo malloc, operando sobre uma região de memória
   fornecida pelo chamador (ou alocada internamente com mf_arena_new).

   Alinhamento: 16 bytes.
   Blocos: header (16 bytes) + payload + footer (16 bytes).

   Build:
     cc -std=c11 -O2 -Wall -Wextra -pedantic memforge.c demo.c -o memforge_demo
   ============================================================ */

#ifndef MEMFORGE_H
#define MEMFORGE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Inicializa o alocador sobre uma região de memória do chamador.
   Retorna 0 em sucesso, -1 em erro (região nula ou pequena demais). */
int mf_init(void *memory, size_t size);

/* Aloca uma arena própria com malloc e a inicializa.
   Retorna 0 em sucesso. Use mf_arena_free para liberar. */
int mf_arena_new(size_t size);

/* Libera a arena criada por mf_arena_new. Não faz nada se a arena
   foi fornecida pelo chamador. */
void mf_arena_free(void);

/* Aloca `size` bytes alinhados a 16. Retorna NULL se não houver espaço. */
void *mf_alloc(size_t size);

/* Aloca `count * size` bytes zerados. Detecta overflow. */
void *mf_calloc(size_t count, size_t size);

/* Redimensiona. Se `ptr` é NULL, equivale a mf_alloc.
   Se `size` é 0, libera e retorna NULL. */
void *mf_realloc(void *ptr, size_t size);

/* Libera um ponteiro obtido de mf_alloc/mf_calloc/mf_realloc. */
void mf_free(void *ptr);

/* Tamanho utilizável do bloco de `ptr`. */
size_t mf_usable(const void *ptr);

typedef struct mf_stats {
    size_t total;        /* bytes da arena */
    size_t used;         /* bytes em blocos alocados */
    size_t free;         /* bytes em blocos livres */
    size_t largest_free; /* maior bloco livre contíguo */
    size_t blocks;       /* total de blocos */
    size_t free_blocks;  /* blocos livres */
} mf_stats;

/* Preenche `out` com o estado atual. Retorna 0 em sucesso. */
int mf_get_stats(mf_stats *out);

/* Verifica a integridade da lista de blocos (sizes, footers, flags).
   Retorna 0 se íntegra, -1 se encontrar corrupção. */
int mf_check(void);

#ifdef __cplusplus
}
#endif

#endif /* MEMFORGE_H */
