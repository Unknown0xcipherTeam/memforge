/* ============================================================
   memforge — alocador de arena com boundary tags.

   Lista implícita: cada bloco conhece seu tamanho no header e no
   footer, então o próximo e o anterior são alcançáveis sem ponteiros.

   Layout de um bloco:

       +----------------+  <- header (16 bytes)
       | size | flags   |
       | magic          |
       +----------------+  <- payload (16-byte aligned)
       | dados...       |
       +----------------+  <- footer (16 bytes, usa 8)
       | size           |
       | padding        |
       +----------------+

   O bit menos significativo de `size` marca "alocado".
   ============================================================ */

#include "memforge.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MF_ALIGN 16u
#define MF_HEADER 16u
#define MF_FOOTER 16u
#define MF_OVERHEAD (MF_HEADER + MF_FOOTER)
#define MF_MIN_PAYLOAD MF_ALIGN
#define MF_MIN_BLOCK (MF_OVERHEAD + MF_MIN_PAYLOAD)
#define MF_MAGIC ((size_t)0x6D656D66u) /* "memf" */

typedef struct mf_block {
    size_t size;  /* total do bloco, bit 0 = alocado */
    size_t magic; /* integridade */
} mf_block;

static unsigned char *g_base;
static size_t g_total;
static int g_owned;

static size_t align_up(size_t value, size_t align)
{
    return (value + (align - 1u)) & ~(align - 1u);
}

static size_t block_size(const mf_block *block)
{
    return block->size & ~(size_t)1u;
}

static int block_allocated(const mf_block *block)
{
    return (int)(block->size & (size_t)1u);
}

static void set_size(mf_block *block, size_t size, int allocated)
{
    block->size = size | (allocated ? (size_t)1u : 0u);
}

static size_t *footer_of(mf_block *block)
{
    return (size_t *)((unsigned char *)block + block_size(block) - MF_FOOTER);
}

static void write_footer(mf_block *block)
{
    *footer_of(block) = block_size(block);
}

static unsigned char *payload_of(mf_block *block)
{
    return (unsigned char *)block + MF_HEADER;
}

static mf_block *block_from_payload(void *ptr)
{
    return (mf_block *)((unsigned char *)ptr - MF_HEADER);
}

static int in_arena(const void *ptr)
{
    const unsigned char *p = (const unsigned char *)ptr;
    return g_base != NULL && p >= g_base && p < g_base + g_total;
}

static mf_block *next_block(mf_block *block)
{
    unsigned char *next = (unsigned char *)block + block_size(block);
    if (next >= g_base + g_total) {
        return NULL;
    }
    return (mf_block *)next;
}

static mf_block *prev_block(mf_block *block)
{
    if ((unsigned char *)block <= g_base) {
        return NULL;
    }
    size_t previous_size = *(size_t *)((unsigned char *)block - MF_FOOTER);
    if (previous_size < MF_MIN_BLOCK || previous_size > g_total) {
        return NULL;
    }
    mf_block *previous = (mf_block *)((unsigned char *)block - previous_size);
    if (!in_arena(previous)) {
        return NULL;
    }
    return previous;
}

static void make_free_block(mf_block *block, size_t size)
{
    block->magic = MF_MAGIC;
    set_size(block, size, 0);
    write_footer(block);
}

static void split_block(mf_block *block, size_t wanted)
{
    size_t total = block_size(block);
    size_t remainder = total - wanted;

    if (remainder < MF_MIN_BLOCK) {
        return;
    }

    set_size(block, wanted, 0);
    write_footer(block);

    mf_block *rest = (mf_block *)((unsigned char *)block + wanted);
    make_free_block(rest, remainder);
}

static void coalesce(mf_block *block)
{
    mf_block *next = next_block(block);
    if (next != NULL && !block_allocated(next) && next->magic == MF_MAGIC) {
        set_size(block, block_size(block) + block_size(next), 0);
        write_footer(block);
    }

    mf_block *previous = prev_block(block);
    if (previous != NULL && !block_allocated(previous) && previous->magic == MF_MAGIC) {
        set_size(previous, block_size(previous) + block_size(block), 0);
        write_footer(previous);
    }
}

/* ---------- API ---------- */

int mf_init(void *memory, size_t size)
{
    if (memory == NULL) {
        return -1;
    }

    uintptr_t raw = (uintptr_t)memory;
    uintptr_t aligned = (raw + (MF_ALIGN - 1u)) & ~(uintptr_t)(MF_ALIGN - 1u);
    size_t padding = (size_t)(aligned - raw);

    if (size <= padding) {
        return -1;
    }

    size_t usable = size - padding;
    usable &= ~(size_t)(MF_ALIGN - 1u);

    if (usable < MF_MIN_BLOCK) {
        return -1;
    }

    g_base = (unsigned char *)aligned;
    g_total = usable;
    g_owned = 0;

    mf_block *first = (mf_block *)g_base;
    make_free_block(first, usable);

    return 0;
}

int mf_arena_new(size_t size)
{
    if (size < MF_MIN_BLOCK + MF_ALIGN) {
        return -1;
    }

    void *memory = malloc(size);
    if (memory == NULL) {
        return -1;
    }

    if (mf_init(memory, size) != 0) {
        free(memory);
        return -1;
    }

    g_owned = 1;
    return 0;
}

void mf_arena_free(void)
{
    if (g_owned && g_base != NULL) {
        free((void *)((uintptr_t)g_base & ~(uintptr_t)(MF_ALIGN - 1u)));
    }
    g_base = NULL;
    g_total = 0;
    g_owned = 0;
}

void *mf_alloc(size_t size)
{
    if (g_base == NULL || size == 0) {
        return NULL;
    }

    size_t wanted = align_up(size, MF_ALIGN) + MF_OVERHEAD;
    if (wanted < MF_MIN_BLOCK) {
        wanted = MF_MIN_BLOCK;
    }
    if (wanted > g_total) {
        return NULL;
    }

    mf_block *block = (mf_block *)g_base;
    while (block != NULL) {
        size_t current = block_size(block);

        if (current < MF_MIN_BLOCK || block->magic != MF_MAGIC) {
            return NULL; /* arena corrompida: falha fechado */
        }

        if (!block_allocated(block) && current >= wanted) {
            split_block(block, wanted);
            set_size(block, block_size(block), 1);
            write_footer(block);
            return payload_of(block);
        }

        block = next_block(block);
    }

    return NULL;
}

void *mf_calloc(size_t count, size_t size)
{
    if (count != 0 && size > (size_t)-1 / count) {
        return NULL; /* overflow */
    }
    size_t total = count * size;
    void *ptr = mf_alloc(total);
    if (ptr != NULL) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void *mf_realloc(void *ptr, size_t size)
{
    if (ptr == NULL) {
        return mf_alloc(size);
    }
    if (size == 0) {
        mf_free(ptr);
        return NULL;
    }

    size_t current = mf_usable(ptr);

    if (current >= size) {
        return ptr;
    }

    void *next = mf_alloc(size);
    if (next == NULL) {
        return NULL;
    }

    memcpy(next, ptr, current);
    mf_free(ptr);
    return next;
}

void mf_free(void *ptr)
{
    if (ptr == NULL || g_base == NULL) {
        return;
    }
    if (!in_arena(ptr)) {
        return;
    }

    mf_block *block = block_from_payload(ptr);
    if (!in_arena(block) || block->magic != MF_MAGIC || !block_allocated(block)) {
        return; /* ponteiro inválido ou double free: ignora */
    }

    set_size(block, block_size(block), 0);
    write_footer(block);
    coalesce(block);
}

size_t mf_usable(const void *ptr)
{
    if (ptr == NULL || g_base == NULL) {
        return 0;
    }
    mf_block *block = block_from_payload((void *)ptr);
    if (!in_arena(block) || block->magic != MF_MAGIC) {
        return 0;
    }
    return block_size(block) - MF_OVERHEAD;
}

int mf_get_stats(mf_stats *out)
{
    if (out == NULL || g_base == NULL) {
        return -1;
    }

    mf_stats stats = {0};
    stats.total = g_total;

    mf_block *block = (mf_block *)g_base;
    while (block != NULL) {
        size_t size = block_size(block);
        if (size < MF_MIN_BLOCK || block->magic != MF_MAGIC) {
            return -1;
        }

        stats.blocks += 1;
        if (block_allocated(block)) {
            stats.used += size;
        } else {
            stats.free += size;
            stats.free_blocks += 1;
            if (size > stats.largest_free) {
                stats.largest_free = size;
            }
        }

        block = next_block(block);
    }

    *out = stats;
    return 0;
}

int mf_check(void)
{
    if (g_base == NULL) {
        return -1;
    }

    size_t walked = 0;
    mf_block *block = (mf_block *)g_base;

    while (block != NULL) {
        size_t size = block_size(block);

        if (size < MF_MIN_BLOCK || (size % MF_ALIGN) != 0) {
            return -1;
        }
        if (block->magic != MF_MAGIC) {
            return -1;
        }
        if (*(size_t *)((unsigned char *)block + size - MF_FOOTER) != size) {
            return -1;
        }

        walked += size;
        if (walked > g_total) {
            return -1;
        }

        block = next_block(block);
    }

    return walked == g_total ? 0 : -1;
}
