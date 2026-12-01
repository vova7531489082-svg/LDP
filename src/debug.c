#include "debug.h"
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>

static FILE *g_log_file = NULL;
static SceUID g_log_mtx = -1;

void dbg_init(void) {
    sceIoMkdir(DATA_PATH, 0777);
    g_log_mtx = sceKernelCreateMutex("ld_log_mtx", 0, 0, NULL);
    g_log_file = fopen(LOG_PATH, "w");
    if (g_log_file) {
        fprintf(g_log_file, "=== Level Devil Vita Loader v0.1 ===\n");
        fflush(g_log_file);
    }
}

void dbg_close(void) {
    if (g_log_file) {
        fflush(g_log_file);
        fclose(g_log_file);
        g_log_file = NULL;
    }
}

void dbg_vlog(const char *fmt, va_list ap) {
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);

    if (g_log_mtx >= 0) sceKernelLockMutex(g_log_mtx, 1, NULL);
    sceClibPrintf("%s", buf);
    if (g_log_file) {
        fputs(buf, g_log_file);
        fflush(g_log_file);
    }
    if (g_log_mtx >= 0) sceKernelUnlockMutex(g_log_mtx, 1);
}

void dbg_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    dbg_vlog(fmt, ap);
    va_end(ap);
}
