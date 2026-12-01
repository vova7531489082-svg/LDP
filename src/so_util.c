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
    uintptr_t rx_min = 0xFFFFFFFF, rx_max = 0;
    uintptr_t rw_min = 0xFFFFFFFF, rw_max = 0;
    for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            dbg_log("[SO]   PT_LOAD[%d]: flags=0x%X vaddr=0x%X filesz=0x%X memsz=0x%X\n",
                    i, (unsigned)phdrs[i].p_flags, (unsigned)phdrs[i].p_vaddr,
                    (unsigned)phdrs[i].p_filesz, (unsigned)phdrs[i].p_memsz);
            if (phdrs[i].p_flags & PF_W) {
                if (phdrs[i].p_vaddr < rw_min) rw_min = phdrs[i].p_vaddr;
                if (phdrs[i].p_vaddr + phdrs[i].p_memsz > rw_max)
                    rw_max = phdrs[i].p_vaddr + phdrs[i].p_memsz;
            } else {
                if (phdrs[i].p_vaddr < rx_min) rx_min = phdrs[i].p_vaddr;
                if (phdrs[i].p_vaddr + phdrs[i].p_memsz > rx_max)
                    rx_max = phdrs[i].p_vaddr + phdrs[i].p_memsz;
            }
        }
    }

    uintptr_t rx_base_off = rx_min & ~0xFFF;
    size_t rx_size = ALIGN_MEM(rx_max - rx_base_off, 0x1000);
    int has_rw = (rw_max > rw_min);
    uintptr_t rw_base_off = has_rw ? (rw_min & ~0xFFF) : 0;
    size_t rw_size = has_rw ? ALIGN_MEM(rw_max - rw_base_off, 0x1000) : 0;

    if (has_rw && rx_base_off + rx_size > rw_base_off) {
        dbg_log("[WARN] RX/RW overlap: rx_end=0x%X rw_start=0x%X\n",
                (unsigned)(rx_base_off + rx_size), (unsigned)rw_base_off);
        rx_size = rw_base_off - rx_base_off;
    }

    static uintptr_t g_next_load_addr = 0x98000000;
    uintptr_t base_hint = load_addr ? load_addr : g_next_load_addr;
    int alloc_ok = 0;

    /* Attempt 1: align RW start to 1MB boundary so Vita SceSysmem never conflicts RX vs RW */
    if (has_rw && !alloc_ok) {
        uintptr_t rw_rel = rw_base_off - rx_base_off;
        uintptr_t target_rw = ALIGN_MEM(base_hint + rw_rel, 0x100000);
        uintptr_t target_rx = target_rw - rw_rel;

        SceKernelAllocMemBlockKernelOpt opt_rx;
        memset(&opt_rx, 0, sizeof(opt_rx));
        opt_rx.size = sizeof(opt_rx);
        opt_rx.attr = 0x1;
        opt_rx.field_C = (SceUInt32)target_rx;

        mod->text_blockid = kuKernelAllocMemBlock("so_rx", SCE_KERNEL_MEMBLOCK_TYPE_USER_RX, rx_size, &opt_rx);
        if (mod->text_blockid >= 0) {
            sceKernelGetMemBlockBase(mod->text_blockid, &mod->text_base);
            SceKernelAllocMemBlockKernelOpt opt_rw;
            memset(&opt_rw, 0, sizeof(opt_rw));
            opt_rw.size = sizeof(opt_rw);
            opt_rw.attr = 0x1;
            opt_rw.field_C = (SceUInt32)((uintptr_t)mod->text_base + rw_rel);

            mod->data_blockid = kuKernelAllocMemBlock("so_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, rw_size, &opt_rw);
            if (mod->data_blockid >= 0) {
                sceKernelGetMemBlockBase(mod->data_blockid, &mod->data_base);
                alloc_ok = 1;
                dbg_log("[SO] Alloc#1 OK: RX=%p (0x%X), RW=%p (0x%X)\n",
                        mod->text_base, (unsigned)rx_size, mod->data_base, (unsigned)rw_size);
            } else {
                dbg_log("[SO] Alloc#1 RW failed at 0x%X: 0x%08X\n",
                        (unsigned)opt_rw.field_C, mod->data_blockid);
                sceKernelFreeMemBlock(mod->text_blockid);
                mod->text_blockid = -1;
            }
        } else {
            dbg_log("[SO] Alloc#1 RX failed at 0x%X: 0x%08X\n",
                    (unsigned)target_rx, mod->text_blockid);
        }
    }

    /* Attempt 2: 1MB-aligned RX base (or kernel auto) + RW right at text_base + rw_rel */
    if (!alloc_ok) {
        uintptr_t target_rx = ALIGN_MEM(base_hint, 0x100000);
        SceKernelAllocMemBlockKernelOpt opt_rx;
        memset(&opt_rx, 0, sizeof(opt_rx));
        opt_rx.size = sizeof(opt_rx);
        opt_rx.attr = 0x1;
        opt_rx.field_C = (SceUInt32)target_rx;

        mod->text_blockid = kuKernelAllocMemBlock("so_rx", SCE_KERNEL_MEMBLOCK_TYPE_USER_RX, rx_size, &opt_rx);
        if (mod->text_blockid < 0) {
            dbg_log("[SO] Alloc#2 RX fixed failed at 0x%X: 0x%08X, trying auto...\n",
                    (unsigned)target_rx, mod->text_blockid);
            memset(&opt_rx, 0, sizeof(opt_rx));
            opt_rx.size = sizeof(opt_rx);
            mod->text_blockid = kuKernelAllocMemBlock("so_rx", SCE_KERNEL_MEMBLOCK_TYPE_USER_RX, rx_size, &opt_rx);
        }
        if (mod->text_blockid >= 0) {
            sceKernelGetMemBlockBase(mod->text_blockid, &mod->text_base);
            if (has_rw) {
                uintptr_t rw_rel = rw_base_off - rx_base_off;
                SceKernelAllocMemBlockKernelOpt opt_rw;
                memset(&opt_rw, 0, sizeof(opt_rw));
                opt_rw.size = sizeof(opt_rw);
                opt_rw.attr = 0x1;
                opt_rw.field_C = (SceUInt32)((uintptr_t)mod->text_base + rw_rel);

                mod->data_blockid = kuKernelAllocMemBlock("so_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, rw_size, &opt_rw);
                if (mod->data_blockid >= 0) {
                    sceKernelGetMemBlockBase(mod->data_blockid, &mod->data_base);
                    alloc_ok = 1;
                    dbg_log("[SO] Alloc#2 OK: RX=%p (0x%X), RW=%p (0x%X)\n",
                            mod->text_base, (unsigned)rx_size, mod->data_base, (unsigned)rw_size);
                } else {
                    dbg_log("[ERR] Alloc#2 RW failed at 0x%X: 0x%08X\n",
                            (unsigned)opt_rw.field_C, mod->data_blockid);
                    sceKernelFreeMemBlock(mod->text_blockid);
                    mod->text_blockid = -1;
                }
            } else {
                alloc_ok = 1;
            }
        } else {
            dbg_log("[ERR] Alloc#2 RX auto failed: 0x%08X\n", mod->text_blockid);
        }
    }

    if (!alloc_ok) {
        free(buf);
        return -4;
    }

    mod->text_size = rx_size;
    mod->data_size = rw_size;
    if (!load_addr) {
        uintptr_t end_addr = has_rw
            ? ((uintptr_t)mod->data_base + rw_size)
            : ((uintptr_t)mod->text_base + rx_size);
        if (end_addr >= g_next_load_addr) {
            g_next_load_addr = ALIGN_MEM(end_addr, 0x100000);
        }
    }
    dbg_log("[SO] Loaded %s: RX=%p (0x%X) RW=%p (0x%X)\n",
            filename, mod->text_base, (unsigned)rx_size, mod->data_base, (unsigned)rw_size);

    uint8_t *zero_page = (uint8_t *)calloc(1, 0x1000);
    for (size_t off = 0; off < rx_size; off += 0x1000) {
        kuKernelCpuUnrestrictedMemcpy((uint8_t *)mod->text_base + off, zero_page, 0x1000);
    }
    free(zero_page);
    if (has_rw) {
        memset(mod->data_base, 0, rw_size);
    }

    for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            if (phdrs[i].p_filesz > 0) {
                uint8_t *dst = (uint8_t *)mod->text_base + (phdrs[i].p_vaddr - rx_base_off);
                if (phdrs[i].p_flags & PF_W) {
                    memcpy(dst, buf + phdrs[i].p_offset, phdrs[i].p_filesz);
                } else {
                    kuKernelCpuUnrestrictedMemcpy(dst, buf + phdrs[i].p_offset, phdrs[i].p_filesz);
                }
            }
        } else if (phdrs[i].p_type == PT_DYNAMIC) {
            mod->dynamic = (Elf32_Dyn *)((uint8_t *)mod->text_base + (phdrs[i].p_vaddr - rx_base_off));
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
            mod->init_array[i]();
        }
    }
    dbg_log("[SO] Constructors done for %s\n", mod->name);
}

so_module *so_find_module(const char *name) {
    if (!name) return NULL;
    for (so_module *m = g_head; m; m = m->next) {
        if (strstr(m->name, name)) return m;
    }
    return NULL;
}

void so_dump_exports(so_module *mod) {
    if (!mod || !mod->dynsym || !mod->dynstr) return;
    int shown = 0;
    dbg_log("[SO] Exports of %s:\n", mod->name);
    for (int i = 0; i < mod->num_dynsym; i++) {
        Elf32_Sym *s = &mod->dynsym[i];
        if (s->st_shndx != SHN_UNDEF && s->st_name) {
            if (shown < 60)
                dbg_log("[SO]   EXP: %s = 0x%08X\n", mod->dynstr + s->st_name, (unsigned)((uintptr_t)mod->text_base + s->st_value));
            shown++;
        }
    }
    dbg_log("[SO] Total exports: %d\n", shown);
}
