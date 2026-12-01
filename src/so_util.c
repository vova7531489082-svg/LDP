#ifndef SCE_KERNEL_MEMBLOCK_TYPE_USER_RX
#define SCE_KERNEL_MEMBLOCK_TYPE_USER_RX 0x0C20D050
#endif
#include "so_util.h"
#include "debug.h"
#include <kubridge.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALIGN_MEM(x, align) (((x) + ((align) - 1)) & ~((align) - 1))

static so_module *g_head = NULL;

static void unresolved_stub(void) {
    dbg_log("[WARN] Called unresolved stub symbol!\n");
}

static uintptr_t find_default_sym(const char *name, so_default_dynlib *tbl, int count) {
    for (int i = 0; i < count; i++) {
        if (strcmp(name, tbl[i].symbol) == 0) {
            return tbl[i].func;
        }
    }
    return 0;
}

uintptr_t so_symbol(so_module *mod, const char *symbol) {
    if (!mod || !mod->dynsym || !mod->dynstr) return 0;
    for (int i = 0; i < mod->num_dynsym; i++) {
        Elf32_Sym *sym = &mod->dynsym[i];
        if (sym->st_shndx == SHN_UNDEF) continue;
        const char *name = mod->dynstr + sym->st_name;
        if (strcmp(name, symbol) == 0) {
            return (uintptr_t)mod->text_base + sym->st_value;
        }
    }
    return 0;
}

uintptr_t so_symbol_global(const char *symbol) {
    for (so_module *m = g_head; m != NULL; m = m->next) {
        uintptr_t addr = so_symbol(m, symbol);
        if (addr) return addr;
    }
    return 0;
}

int so_file_load(so_module *mod, const char *filename, uintptr_t load_addr) {
    memset(mod, 0, sizeof(*mod));
    strncpy(mod->name, filename, sizeof(mod->name) - 1);

    FILE *f = fopen(filename, "rb");
    if (!f) {
        dbg_log("[ERR] Failed to open %s\n", filename);
        return -1;
    }
    fseek(f, 0, SEEK_END);
    size_t fsize = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);

    uint8_t *buf = (uint8_t *)malloc(fsize);
    if (!buf) {
        fclose(f);
        dbg_log("[ERR] Out of memory reading %s (%u bytes)\n", filename, (unsigned)fsize);
        return -2;
    }
    fread(buf, 1, fsize, f);
    fclose(f);

    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)buf;
    if (memcmp(ehdr->e_ident, ELFMAG, SELFMAG) != 0 || ehdr->e_machine != EM_ARM) {
        dbg_log("[ERR] %s is not a valid 32-bit ARM ELF\n", filename);
        free(buf);
        return -3;
    }

    Elf32_Phdr *phdrs = (Elf32_Phdr *)(buf + ehdr->e_phoff);
    uintptr_t min_vaddr = 0xFFFFFFFF;
    uintptr_t max_vaddr = 0;
    for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            if (phdrs[i].p_vaddr < min_vaddr) min_vaddr = phdrs[i].p_vaddr;
            if (phdrs[i].p_vaddr + phdrs[i].p_memsz > max_vaddr)
                max_vaddr = phdrs[i].p_vaddr + phdrs[i].p_memsz;
        }
    }

    size_t total_size = ALIGN_MEM(max_vaddr - min_vaddr, 0x1000);
    SceKernelAllocMemBlockKernelOpt opt;
    memset(&opt, 0, sizeof(opt));
    opt.size = sizeof(opt);
    if (load_addr) {
        opt.attr = 0x1;
        opt.field_C = (SceUInt32)load_addr;
    }

    mod->text_blockid = kuKernelAllocMemBlock("so_rx", SCE_KERNEL_MEMBLOCK_TYPE_USER_RX, total_size, &opt);
    if (mod->text_blockid < 0) {
        dbg_log("[ERR] kuKernelAllocMemBlock failed for %s (size=0x%X): 0x%08X\n",
                filename, (unsigned)total_size, mod->text_blockid);
        free(buf);
        return -4;
    }

    sceKernelGetMemBlockBase(mod->text_blockid, &mod->text_base);
    mod->text_size = total_size;
    dbg_log("[SO] Loaded %s at %p (size=0x%X)\n", filename, mod->text_base, (unsigned)total_size);

    uint8_t *zero_page = (uint8_t *)calloc(1, 0x1000);
    for (size_t off = 0; off < total_size; off += 0x1000) {
        kuKernelCpuUnrestrictedMemcpy((uint8_t *)mod->text_base + off, zero_page, 0x1000);
    }
    free(zero_page);

    for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            kuKernelCpuUnrestrictedMemcpy(
                (uint8_t *)mod->text_base + (phdrs[i].p_vaddr - min_vaddr),
                buf + phdrs[i].p_offset,
                phdrs[i].p_filesz
            );
        } else if (phdrs[i].p_type == PT_DYNAMIC) {
            mod->dynamic = (Elf32_Dyn *)((uint8_t *)mod->text_base + (phdrs[i].p_vaddr - min_vaddr));
        }
    }

    if (mod->dynamic) {
        uint32_t sym_count_from_hash = 0;
        for (Elf32_Dyn *d = mod->dynamic; d->d_tag != DT_NULL; d++) {
            switch (d->d_tag) {
                case DT_SYMTAB:
                    mod->dynsym = (Elf32_Sym *)((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    break;
                case DT_STRTAB:
                    mod->dynstr = (const char *)((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    break;
                case DT_HASH: {
                    uint32_t *hash = (uint32_t *)((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    sym_count_from_hash = hash[1];
                    break;
                }
                case DT_REL:
                    mod->reldyn = (Elf32_Rel *)((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    break;
                case DT_RELSZ:
                    mod->num_reldyn = d->d_un.d_val / sizeof(Elf32_Rel);
                    break;
                case DT_JMPREL:
                    mod->relplt = (Elf32_Rel *)((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    break;
                case DT_PLTRELSZ:
                    mod->num_relplt = d->d_un.d_val / sizeof(Elf32_Rel);
                    break;
                case DT_INIT_ARRAY:
                    mod->init_array = (void (**)(void))((uint8_t *)mod->text_base + d->d_un.d_ptr);
                    break;
                case DT_INIT_ARRAYSZ:
                    mod->num_init_array = d->d_un.d_val / sizeof(void *);
                    break;
            }
        }
        mod->num_dynsym = (int)sym_count_from_hash;
    }

    free(buf);
    mod->next = g_head;
    g_head = mod;
    dbg_log("[SO] %s: dynsym=%d, reldyn=%d, relplt=%d, init_array=%d\n",
            filename, mod->num_dynsym, mod->num_reldyn, mod->num_relplt, mod->num_init_array);
    return 0;
}

static void apply_rel_table(so_module *mod, Elf32_Rel *rels, int count,
                            so_default_dynlib *tbl, int tbl_count, int *missing_count) {
    for (int i = 0; i < count; i++) {
        uint32_t type = ELF32_R_TYPE(rels[i].r_info);
        uint32_t sym_idx = ELF32_R_SYM(rels[i].r_info);
        uintptr_t *ptr = (uintptr_t *)((uint8_t *)mod->text_base + rels[i].r_offset);

        if (type == R_ARM_RELATIVE) {
            uintptr_t val = *ptr + (uintptr_t)mod->text_base;
            kuKernelCpuUnrestrictedMemcpy(ptr, &val, sizeof(val));
        } else if (type == R_ARM_ABS32 || type == R_ARM_GLOB_DAT || type == R_ARM_JUMP_SLOT) {
            Elf32_Sym *sym = &mod->dynsym[sym_idx];
            const char *name = mod->dynstr + sym->st_name;
            uintptr_t val = 0;

            if (sym->st_shndx != SHN_UNDEF) {
                val = (uintptr_t)mod->text_base + sym->st_value;
            } else {
                val = find_default_sym(name, tbl, tbl_count);
                if (!val) val = so_symbol_global(name);
                if (!val) {
                    if (ELF32_ST_BIND(sym->st_info) == STB_WEAK) {
                        val = 0;
                    } else {
                        dbg_log("[MISSING] %s -> %s\n", mod->name, name);
                        val = (uintptr_t)&unresolved_stub;
                        (*missing_count)++;
                    }
                }
            }
            if (type == R_ARM_ABS32) {
                val += *ptr;
            }
            kuKernelCpuUnrestrictedMemcpy(ptr, &val, sizeof(val));
        }
    }
}

int so_relocate(so_module *mod) {
    return 0;
}

int so_resolve(so_module *mod, so_default_dynlib *default_dynlib, int size_default_dynlib, int default_dynlib_only) {
    (void)default_dynlib_only;
    int missing = 0;
    if (mod->reldyn) apply_rel_table(mod, mod->reldyn, mod->num_reldyn, default_dynlib, size_default_dynlib, &missing);
    if (mod->relplt) apply_rel_table(mod, mod->relplt, mod->num_relplt, default_dynlib, size_default_dynlib, &missing);
    dbg_log("[SO] Resolved %s (missing symbols: %d)\n", mod->name, missing);
    return missing;
}

void so_flush_caches(so_module *mod) {
    kuKernelFlushCaches(mod->text_base, mod->text_size);
}

void so_initialize(so_module *mod) {
    dbg_log("[SO] Running %d constructors for %s...\n", mod->num_init_array, mod->name);
    for (int i = 0; i < mod->num_init_array; i++) {
        uintptr_t fn = (uintptr_t)mod->init_array[i];
        if (fn && fn != (uintptr_t)-1) {
            dbg_log("[SO]   init[%d] = 0x%08X\n", i, (unsigned int)fn);
            mod->init_array[i]();
        }
    }
    dbg_log("[SO] Constructors done for %s\n", mod->name);
}
