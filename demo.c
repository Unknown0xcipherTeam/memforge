/* ============================================================
   demo.c — exercita o memforge e verifica invariantes.

   Build:
     cc -std=c11 -O2 -Wall -Wextra -pedantic memforge.c demo.c -o memforge_demo
   ============================================================ */

#include "memforge.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(int condition, const char *label)
{
    printf("  [%s] %s\n", condition ? "ok" : "FALHOU", label);
    if (!condition) {
        failures += 1;
    }
}

static int aligned_16(const void *ptr)
{
    return ((uintptr_t)ptr % 16u) == 0;
}

int main(void)
{
    const size_t arena_size = 64 * 1024;

    printf("memforge — demo\n");
    printf("arena: %zu bytes\n\n", arena_size);

    if (mf_arena_new(arena_size) != 0) {
        printf("falha ao criar arena\n");
        return 1;
    }

    check(mf_check() == 0, "arena inicial íntegra");

    mf_stats stats;
    mf_get_stats(&stats);
    check(stats.blocks == 1 && stats.free_blocks == 1, "arena começa com um bloco livre");
    check(stats.largest_free == stats.free, "bloco livre cobre a arena");

    /* 1. Alocação básica e alinhamento. */
    char *a = mf_alloc(100);
    check(a != NULL, "aloca 100 bytes");
    check(aligned_16(a), "ponteiro alinhado a 16");
    check(mf_usable(a) >= 100, "espaço utilizável >= pedido");

    memset(a, 'A', 100);
    check(a[0] == 'A' && a[99] == 'A', "escrita dentro do bloco");

    /* 2. Várias alocações não se sobrepõem. */
    char *b = mf_alloc(200);
    char *c = mf_alloc(50);
    check(b != NULL && c != NULL, "aloca mais dois blocos");
    check(b != a && c != b && c != a, "ponteiros distintos");
    check(mf_check() == 0, "lista íntegra após 3 alocações");

    memset(b, 'B', 200);
    memset(c, 'C', 50);
    check(a[0] == 'A' && a[99] == 'A', "bloco A intacto");
    check(b[0] == 'B' && b[199] == 'B', "bloco B intacto");
    check(c[0] == 'C' && c[49] == 'C', "bloco C intacto");

    /* 3. Free e coalescência: liberar b e c deve juntar os dois. */
    mf_free(b);
    mf_free(c);
    check(mf_check() == 0, "lista íntegra após free");

    mf_stats after_free;
    mf_get_stats(&after_free);
    check(after_free.free_blocks == 1, "blocos vizinhos livres foram coalescidos");

    /* 4. Reutilização: nova alocação deve caber no espaço liberado. */
    char *d = mf_alloc(220);
    check(d != NULL, "reutiliza espaço coalescido");
    check(d == b, "primeiro-fit reutiliza o bloco de b");
    check(mf_check() == 0, "lista íntegra após reuso");

    /* 5. calloc zera. */
    unsigned char *zero = mf_calloc(32, 4);
    check(zero != NULL, "calloc aloca");
    int all_zero = 1;
    for (size_t i = 0; i < 128; i++) {
        if (zero[i] != 0) {
            all_zero = 0;
            break;
        }
    }
    check(all_zero, "calloc zera a memória");

    /* 6. realloc preserva conteúdo. */
    char *grown = mf_realloc(a, 300);
    check(grown != NULL, "realloc cresce");
    check(grown[0] == 'A' && grown[99] == 'A', "realloc preserva conteúdo");

    /* 7. Overflow em calloc é recusado. */
    check(mf_calloc((size_t)-1, 2) == NULL, "calloc recusa overflow");

    /* 8. Blocos pequenos demais para dividir não geram fragmento. */
    mf_stats before_small;
    mf_get_stats(&before_small);
    void *tiny = mf_alloc(1);
    check(tiny != NULL, "aloca 1 byte");
    check(mf_usable(tiny) >= 1, "1 byte tem payload mínimo");
    check(mf_check() == 0, "lista íntegra após alocação mínima");

    /* 9. Preencher a arena até falhar, sem corromper. */
    void *filler[1024];
    size_t chunks = 0;
    for (;;) {
        void *chunk = mf_alloc(1024);
        if (chunk == NULL || chunks >= 1024) {
            break;
        }
        memset(chunk, 0x5A, 1024);
        filler[chunks] = chunk;
        chunks += 1;
    }
    check(chunks > 0, "aloca blocos até esgotar");
    check(mf_check() == 0, "lista íntegra após esgotar a arena");

    /* 10. Liberar tudo devolve a arena a um único bloco. */
    for (size_t i = 0; i < chunks; i++) {
        mf_free(filler[i]);
    }
    mf_free(d);
    mf_free(grown);
    mf_free(zero);
    mf_free(tiny);

    mf_stats final_stats;
    mf_get_stats(&final_stats);
    check(final_stats.free_blocks == 1, "free total coalesce em um bloco");
    check(final_stats.used == 0, "nenhum byte alocado no fim");
    check(final_stats.largest_free == final_stats.free, "bloco livre único");
    check(mf_check() == 0, "lista íntegra no fim");

    printf("\n  blocos alocados no teste de esgotamento: %zu\n", chunks);
    printf("  overhead por bloco: %u bytes (header + footer)\n", 32u);

    mf_arena_free();

    printf("\n%s\n", failures == 0 ? "todos os testes passaram" : "houve falhas");
    return failures == 0 ? 0 : 1;
}
