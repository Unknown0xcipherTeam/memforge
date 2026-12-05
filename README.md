# memforge

Alocador de memória em C11 sobre uma arena, com lista implícita e boundary
tags. Sem dependências e sem chamadas escondidas a `malloc` no caminho de
alocação.

## Recursos

- `mf_alloc`, `mf_calloc`, `mf_realloc`, `mf_free` no estilo `malloc`.
- Alinhamento de 16 bytes.
- Boundary tags: header e footer com o tamanho de cada bloco.
- Split no primeiro ajuste e coalescência de vizinhos livres no `free`.
- Arena fornecida pelo chamador ou criada com `mf_arena_new`.
- `mf_get_stats` para uso, livre, maior bloco e contagem.
- `mf_check` valida a lista inteira (tamanhos, footers, flags, magic).
- Falha fechado: ponteiro inválido ou arena corrompida não causa escrita.
- Detecta overflow em `calloc`.

## Build

```bash
cc -std=c11 -O2 -Wall -Wextra -pedantic memforge.c demo.c -o memforge_demo
./memforge_demo
```

Ou:

```bash
make
make run
```

Windows com MSVC:

```bat
cl /std:c11 /W4 memforge.c demo.c /Fe:memforge_demo.exe
memforge_demo.exe
```

## API

```c
int  mf_init(void *memory, size_t size);
int  mf_arena_new(size_t size);
void mf_arena_free(void);

void *mf_alloc(size_t size);
void *mf_calloc(size_t count, size_t size);
void *mf_realloc(void *ptr, size_t size);
void  mf_free(void *ptr);

size_t mf_usable(const void *ptr);
int    mf_get_stats(mf_stats *out);
int    mf_check(void);
```

Exemplo:

```c
#include "memforge.h"

int main(void) {
    if (mf_arena_new(64 * 1024) != 0) return 1;

    char *buffer = mf_alloc(128);
    if (buffer) {
        buffer[0] = 'x';
        mf_free(buffer);
    }

    mf_arena_free();
    return 0;
}
```

## Layout de bloco

```
+----------------+  <- header (16 bytes): size | flag, magic
+----------------+  <- payload (alinhado a 16)
| dados...       |
+----------------+  <- footer (16 bytes): size
```

O bit 0 do tamanho marca "alocado". O footer permite encontrar o bloco
anterior sem ponteiros extras. Header e footer somam 32 bytes de overhead por
bloco; o payload mínimo é de 16 bytes, então o menor bloco é 48 bytes.

## Como funciona

- **Init:** alinha a região a 16, arredonda o tamanho para múltiplo de 16 e
  cria um único bloco livre cobrindo tudo.
- **Alloc:** varre a lista em primeiro ajuste. Se o bloco livre sobra pelo menos
  um bloco mínimo, divide; marca o bloco como alocado.
- **Free:** limpa o bit de alocado e coalesce com o próximo e o anterior, se
  ambos estiverem livres.
- **Realloc:** devolve o mesmo ponteiro se o bloco atual já comporta o tamanho;
  caso contrário aloca, copia e libera.
- **Check:** percorre a lista somando tamanhos, conferindo alinhamento, magic e
  footer, e exige que a soma feche exatamente com o tamanho da arena.

## Limitações

- Não é thread-safe: uma arena por thread ou um mutex externo.
- Primeiro ajuste é O(n) por alocação; adequado a arenas de tamanho moderado.
- `mf_arena_free` só libera memória criada por `mf_arena_new`.

## Estrutura

```
memforge/
├── memforge.h
├── memforge.c
├── demo.c
├── Makefile
└── README.md
```

## Licença

MIT.
