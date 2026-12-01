#ifndef LD_SO_UTIL_H
#define LD_SO_UTIL_H

#include <stdint.h>
#include <stddef.h>
#include <elf.h>
#include <psp2/types.h>

typedef struct {
    const char *symbol;
    uintptr_t func;
} so_default_dynlib;

typedef struct so_module {
    struct so_module *next;
    char name[128];

    SceUID text_blockid;
    SceUID data_blockid;

    void *text_base;
    size_t text_size;

    void *data_base;
    size_t data_size;

    void *ehdr;
    void *phdr;
    void *shdr;
    int n_phdr;

    Elf32_Dyn *dynamic;
    Elf32_Sym *dynsym;
    int num_dynsym;
    const char *dynstr;

    Elf32_Rel *reldyn;
    int num_reldyn;
    Elf32_Rel *relplt;
    int num_relplt;

    void (**init_array)(void);
    int num_init_array;
} so_module;

int so_file_load(so_module *mod, const char *filename, uintptr_t load_addr);
int so_relocate(so_module *mod);
int so_resolve(so_module *mod, so_default_dynlib *default_dynlib, int size_default_dynlib, int default_dynlib_only);
void so_flush_caches(so_module *mod);
void so_initialize(so_module *mod);
uintptr_t so_symbol(so_module *mod, const char *symbol);
uintptr_t so_symbol_global(const char *symbol);

so_module *so_find_module(const char *name);
void so_dump_exports(so_module *mod);

#endif
