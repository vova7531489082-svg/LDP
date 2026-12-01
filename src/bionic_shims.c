#include <locale.h>
#include "bionic_shims.h"
#include "gl_shims.h"
#include "debug.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <semaphore.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <psp2/kernel/processmgr.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <psp2/kernel/threadmgr.h>
#include "bionic_pthread.h"

/* Fake Bionic __sF[3] for stdin, stdout, stderr */
static uint8_t g_bionic_sF[3][88];
static uintptr_t g_stack_chk_guard = 0xDEADBEEF;

static int is_bionic_stdout(FILE *f) {
    return (void *)f == (void *)&g_bionic_sF[1] || (void *)f == (void *)&g_bionic_sF[2];
}

static void stack_chk_fail_shim(void) {
    dbg_log("[FATAL] __stack_chk_fail triggered!\n");
    abort();
}

static int *errno_shim(void) {
    return &errno;
}

static int cxa_atexit_shim(void (*func)(void *), void *arg, void *dso) {
    (void)func; (void)arg; (void)dso;
    return 0;
}

static void cxa_finalize_shim(void *dso) {
    (void)dso;
}

/* Android logging */
static int android_log_print_shim(int prio, const char *tag, const char *fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    dbg_log("[ALOG/%d %s] %s\n", prio, tag ? tag : "?", msg);
    return 0;
}

static int android_log_write_shim(int prio, const char *tag, const char *text) {
    dbg_log("[ALOG/%d %s] %s\n", prio, tag ? tag : "?", text ? text : "");
    return 0;
}

static void android_log_assert_shim(const char *cond, const char *tag, const char *fmt, ...) {
    dbg_log("[ASSERT %s] cond=%s\n", tag ? tag : "?", cond ? cond : "?");
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        dbg_vlog(fmt, ap);
        va_end(ap);
        dbg_log("\n");
    }
    abort();
}

/* Path remapping into ux0:data/leveldevil/assets/ */
static void remap_path(const char *path, char *out, size_t out_sz) {
    if (!path) {
        out[0] = '\0';
        return;
    }
    if (strncmp(path, "ux0:", 4) == 0) {
        snprintf(out, out_sz, "%s", path);
    } else if (path[0] == '/') {
        snprintf(out, out_sz, "%s/assets%s", DATA_PATH, path);
    } else {
        snprintf(out, out_sz, "%s/assets/%s", DATA_PATH, path);
    }
}

static FILE *fopen_shim(const char *path, const char *mode) {
    static int s_fn = 0; if (s_fn++ < 40) dbg_log("[FS] fopen('%s', '%s')\n", path ? path : "null", mode ? mode : "null");
    char mapped[512];
    remap_path(path, mapped, sizeof(mapped));
    FILE *f = fopen(mapped, mode);
    if (!f && path && path[0] != '/') {
        snprintf(mapped, sizeof(mapped), "%s/%s", DATA_PATH, path);
        f = fopen(mapped, mode);
    }
    if (!f) {
        dbg_log("[FS] fopen miss: '%s' (%s)\n", path ? path : "null", mode ? mode : "?");
    }
    return f;
}

static int open_shim(const char *path, int flags, ...) {
    static int s_on = 0; if (s_on++ < 40) dbg_log("[FS] open('%s', 0x%X)\n", path ? path : "null", flags);
    char mapped[512];
    remap_path(path, mapped, sizeof(mapped));
    int fd = open(mapped, flags, 0666);
    if (fd < 0 && path && path[0] != '/') {
        snprintf(mapped, sizeof(mapped), "%s/%s", DATA_PATH, path);
        fd = open(mapped, flags, 0666);
    }
    return fd;
}

static int fprintf_shim(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r;
    if (is_bionic_stdout(f)) {
        dbg_vlog(fmt, ap);
        r = 0;
    } else {
        r = vfprintf(f, fmt, ap);
    }
    va_end(ap);
    return r;
}

static int vfprintf_shim(FILE *f, const char *fmt, va_list ap) {
    if (is_bionic_stdout(f)) {
        dbg_vlog(fmt, ap);
        return 0;
    }
    return vfprintf(f, fmt, ap);
}

static int printf_shim(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    dbg_vlog(fmt, ap);
    va_end(ap);
    return 0;
}

static int fputs_shim(const char *s, FILE *f) {
    if (is_bionic_stdout(f)) {
        dbg_log("%s", s ? s : "");
        return 0;
    }
    return fputs(s, f);
}

static int fflush_shim(FILE *f) {
    if (!f || is_bionic_stdout(f)) return 0;
    return fflush(f);
}

/* dlopen / dlsym bridge */
static void *dlopen_shim(const char *filename, int flag) {
    (void)flag;
    dbg_log("[DL] dlopen('%s')\n", filename ? filename : "NULL");
    so_module *m = so_find_module(filename);
    return m ? (void *)m : (void *)0x1337;
}

static void *dlsym_shim(void *handle, const char *symbol) {
    (void)handle;
    if (!symbol) return NULL;
    uintptr_t addr = 0;
    if (handle && handle != (void *)0x1337) addr = so_symbol((so_module *)handle, symbol);
    if (!addr) addr = so_symbol_global(symbol);
    if (addr) {
        dbg_log("[DL] dlsym HIT(so): '%s' -> 0x%08X\n", symbol, (unsigned int)addr);
        return (void *)addr;
    }
    int count = 0;
    so_default_dynlib *tbl = get_bionic_dynlib(&count);
    for (int i = 0; i < count; i++) {
        if (strcmp(tbl[i].symbol, symbol) == 0) {
            return (void *)tbl[i].func;
        }
    }
    dbg_log("[DL] dlsym MISS: '%s'\n", symbol);
    return NULL;
}

static int dlclose_shim(void *handle) {
    (void)handle;
    return 0;
}

static const char *dlerror_shim(void) {
    return "dlerror_shim";
}

/* Android NDK ANativeWindow / ALooper / ASensor / OpenSLES stubs */
static void *ANativeWindow_fromSurface_shim(void *env, void *surface) {
    (void)env; (void)surface;
    return (void *)0x1001;
}
static int32_t ANativeWindow_getWidth_shim(void *w) { (void)w; return 960; }
static int32_t ANativeWindow_getHeight_shim(void *w) { (void)w; return 544; }
static int32_t ANativeWindow_setBuffersGeometry_shim(void *w, int32_t width, int32_t height, int32_t fmt) {
    (void)w; (void)width; (void)height; (void)fmt; return 0;
}
static void ANativeWindow_release_shim(void *w) { (void)w; }

static void *ALooper_forThread_shim(void) { return (void *)0x2001; }
static void *ALooper_prepare_shim(int opts) { (void)opts; return (void *)0x2001; }
static int ALooper_pollAll_shim(int timeout, int *outFd, int *outEvents, void **outData) {
    (void)timeout; (void)outFd; (void)outEvents; (void)outData;
    return -3; /* ALOOPER_POLL_TIMEOUT */
}

static void *ASensorManager_getInstance_shim(void) { return NULL; }
static int ASensorManager_getSensorList_shim(void *m, void *l) { (void)m; (void)l; return 0; }
static void *ASensorManager_createEventQueue_shim(void *m, void *l, int i, void *cb, void *d) {
    (void)m; (void)l; (void)i; (void)cb; (void)d; return NULL;
}
static int ASensorManager_destroyEventQueue_shim(void *m, void *q) { (void)m; (void)q; return 0; }
static int ASensorEventQueue_enableSensor_shim(void *q, void *s) { (void)q; (void)s; return -1; }
static int ASensorEventQueue_disableSensor_shim(void *q, void *s) { (void)q; (void)s; return 0; }
static int ASensorEventQueue_getEvents_shim(void *q, void *e, size_t c) { (void)q; (void)e; (void)c; return 0; }
static const char *ASensor_getName_shim(void *s) { (void)s; return "none"; }
static int ASensor_getType_shim(void *s) { (void)s; return 0; }

static int slCreateEngine_shim(void *eng, uint32_t numOpts, const void *opts, uint32_t numIf, const void *ids, const void *req) {
    (void)eng; (void)numOpts; (void)opts; (void)numIf; (void)ids; (void)req;
    dbg_log("[AUDIO] slCreateEngine stubbed (silent v0.1)\n");
    return 1; /* SL_RESULT_PRECONDITIONS_VIOLATED -> graceful silent fallback */
}

static uint32_t g_sl_iid_dummy = 0;

static int system_property_get_shim(const char *name, char *value) {
    if (value) value[0] = '\0';
    dbg_log("[PROP] __system_property_get('%s')\n", name ? name : "?");
    return 0;
}

static int isfinitef_shim(float x) { return isfinite(x); }
static int ret0_shim(void) { return 0; }
static int ret_neg1_shim(void) { return -1; }

/* Bionic 32-bit stat layout conversion */
struct bionic_stat {
    uint64_t st_dev;
    uint8_t  __pad0[4];
    uint32_t __st_ino;
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    uint8_t  __pad3[4];
    int64_t  st_size;
    uint32_t st_blksize;
    uint64_t st_blocks;
    uint32_t st_atime_sec;
    uint32_t st_atime_nsec;
    uint32_t st_mtime_sec;
    uint32_t st_mtime_nsec;
    uint32_t st_ctime_sec;
    uint32_t st_ctime_nsec;
    uint64_t st_ino;
};

static int stat_shim(const char *path, struct bionic_stat *bst) {
    char mapped[512];
    remap_path(path, mapped, sizeof(mapped));
    struct stat st;
    int r = stat(mapped, &st);
    if (r != 0 && path && path[0] != '/') {
        snprintf(mapped, sizeof(mapped), "%s/%s", DATA_PATH, path);
        r = stat(mapped, &st);
    }
    if (r == 0 && bst) {
        memset(bst, 0, sizeof(*bst));
        bst->st_mode = st.st_mode;
        bst->st_size = st.st_size;
        bst->st_mtime_sec = (uint32_t)st.st_mtime;
        bst->st_ino = st.st_ino;
    }
    return r;
}

static int fstat_shim(int fd, struct bionic_stat *bst) {
    struct stat st;
    int r = fstat(fd, &st);
    if (r == 0 && bst) {
        memset(bst, 0, sizeof(*bst));
        bst->st_mode = st.st_mode;
        bst->st_size = st.st_size;
        bst->st_mtime_sec = (uint32_t)st.st_mtime;
        bst->st_ino = st.st_ino;
    }
    return r;
}

static so_default_dynlib g_dynlib[512];
static int g_dynlib_count = 0;

static void add_sym(const char *name, uintptr_t fn) {
    if (g_dynlib_count < (int)(sizeof(g_dynlib) / sizeof(g_dynlib[0]))) {
        g_dynlib[g_dynlib_count].symbol = name;
        g_dynlib[g_dynlib_count].func = fn;
        g_dynlib_count++;
    }
}

#define ADD(n, f) add_sym(n, (uintptr_t)(f))

static char *g_dummy_environ_arr[] = { NULL };
static char **g_dummy_environ = g_dummy_environ_arr;

static size_t fwrite_shim(const void *ptr, size_t size, size_t nmemb, FILE *f) {
    if ((const uint8_t *)f >= &g_bionic_sF[0][0] && (const uint8_t *)f < &g_bionic_sF[3][0]) {
        size_t total = size * nmemb;
        if (ptr && total > 0) {
            char buf[256];
            size_t n = total < sizeof(buf) - 1 ? total : sizeof(buf) - 1;
            memcpy(buf, ptr, n);
            buf[n] = '\0';
            dbg_log("[STDIO] %s\n", buf);
        }
        return nmemb;
    }
    return fwrite(ptr, size, nmemb, f);
}

static void abort_shim(void) {
    dbg_log("[FATAL] abort() called!\n");
    dbg_close();
    sceKernelExitProcess(0);
}

static void __attribute__((unused)) exit_shim(int code) {
    dbg_log("[FATAL] exit(%d) called!\n", code);
    dbg_close();
    sceKernelExitProcess(0);
}
static void *mmap_shim(void *addr, size_t length, int prot, int flags, int fd, long offset) {
    (void)addr; (void)prot; (void)flags; (void)fd; (void)offset;
    size_t sz = length ? length : 4096;
    void *p = memalign(0x1000, sz);
    if (p) memset(p, 0, sz);
    dbg_log("[MMAP] len=0x%X -> %p\n", (unsigned)sz, p);
    return p ? p : (void *)-1;
}

static int munmap_shim(void *addr, size_t length) {
    (void)length;
    if (addr && addr != (void *)-1) free(addr);
    return 0;
}

static void *memmem_shim(const void *haystack, size_t hlen, const void *needle, size_t nlen) {
    if (!nlen) return (void *)haystack;
    if (hlen < nlen) return NULL;
    const unsigned char *h = (const unsigned char *)haystack;
    const unsigned char *n = (const unsigned char *)needle;
    for (size_t i = 0; i <= hlen - nlen; i++) {
        if (h[i] == n[0] && memcmp(h + i, n, nlen) == 0) return (void *)(h + i);
    }
    return NULL;
}

static char *basename_shim(char *path) {
    if (!path || !*path) return ".";
    char *p = strrchr(path, '/');
    return p ? p + 1 : path;
}

static char *realpath_shim(const char *path, char *resolved) {
    if (!path) return NULL;
    if (!resolved) {
        char *res = (char *)malloc(strlen(path) + 1);
        if (res) strcpy(res, path);
        return res;
    }
    strcpy(resolved, path);
    return resolved;
}

static const char *gai_strerror_shim(int err) {
    (void)err;
    return "network disabled";
}

so_default_dynlib *get_bionic_dynlib(int *out_count) {
    if (g_dynlib_count == 0) {
        /* Runtime / Bionic internals */
        ADD("__cxa_atexit", cxa_atexit_shim);
        ADD("__cxa_finalize", cxa_finalize_shim);
        ADD("__errno", errno_shim);
        ADD("__isfinitef", isfinitef_shim);
        ADD("__sF", g_bionic_sF);
        ADD("__stack_chk_fail", stack_chk_fail_shim);
        ADD("__stack_chk_guard", &g_stack_chk_guard);
        ADD("__system_property_get", system_property_get_shim);
        ADD("__android_log_print", android_log_print_shim);
        ADD("__android_log_write", android_log_write_shim);
        ADD("__android_log_assert", android_log_assert_shim);

        /* Memory & strings */
        ADD("malloc", malloc);
        ADD("calloc", calloc);
        ADD("realloc", realloc);
        ADD("free", free);
        ADD("memcpy", memcpy);
        ADD("memmove", memmove);
        ADD("memset", memset);
        ADD("memcmp", memcmp);
        ADD("memchr", memchr);
        ADD("strlen", strlen);
        ADD("strcmp", strcmp);
        ADD("strncmp", strncmp);
        ADD("strcasecmp", strcasecmp);
        ADD("strncasecmp", strncasecmp);
        ADD("strcpy", strcpy);
        ADD("strncpy", strncpy);
        ADD("strdup", strdup);
        ADD("strchr", strchr);
        ADD("strrchr", strrchr);
        ADD("strstr", strstr);
        ADD("strpbrk", strpbrk);
        ADD("strtok_r", strtok_r);
        ADD("strtol", strtol);
        ADD("strtoul", strtoul);
        ADD("strtoll", strtoll);
        ADD("strtoull", strtoull);
        ADD("strtod", strtod);
        ADD("atoi", atoi);
        ADD("atof", atof);
        ADD("strerror", strerror);
        ADD("stpcpy", stpcpy);
        ADD("strlcpy", strlcpy);
        ADD("strlcat", strlcat);
        ADD("qsort", qsort);
        ADD("bsearch", bsearch);

        /* ctype & wchar */
        ADD("isalnum", isalnum);
        ADD("isalpha", isalpha);
        ADD("iscntrl", iscntrl);
        ADD("isdigit", isdigit);
        ADD("isgraph", isgraph);
        ADD("islower", islower);
        ADD("isprint", isprint);
        ADD("ispunct", ispunct);
        ADD("isspace", isspace);
        ADD("isupper", isupper);
        ADD("isxdigit", isxdigit);
        ADD("tolower", tolower);
        ADD("toupper", toupper);
        ADD("wcslen", wcslen);
        ADD("wcsncpy", wcsncpy);
        ADD("wcstombs", wcstombs);
        ADD("wmemchr", wmemchr);
        ADD("wmemcmp", wmemcmp);
        ADD("wmemcpy", wmemcpy);
        ADD("wmemmove", wmemmove);
        ADD("wmemset", wmemset);

        /* stdio / files */
        ADD("fopen", fopen_shim);
        ADD("fclose", fclose);
        ADD("fread", fread);
        ADD("fwrite", fwrite_shim);
        ADD("fseek", fseek);
        ADD("ftell", ftell);
        ADD("feof", feof);
        ADD("ferror", ferror);
        ADD("clearerr", clearerr);
        ADD("fflush", fflush_shim);
        ADD("fgetc", fgetc);
        ADD("fgets", fgets);
        ADD("fputc", fputc);
        ADD("fputs", fputs_shim);
        ADD("fileno", fileno);
        ADD("fdopen", fdopen);
        ADD("fprintf", fprintf_shim);
        ADD("vfprintf", vfprintf_shim);
        ADD("printf", printf_shim);
        ADD("sprintf", sprintf);
        ADD("snprintf", snprintf);
        ADD("vsnprintf", vsnprintf);
        ADD("sscanf", sscanf);
        ADD("vsscanf", vsscanf);
        ADD("puts", puts);
        ADD("putchar", putchar);
        ADD("getchar", getchar);
        ADD("setbuf", setbuf);
        ADD("open", open_shim);
        ADD("close", close);
        ADD("read", read);
        ADD("write", write);
        ADD("lseek", lseek);
        ADD("stat", stat_shim);
        ADD("fstat", fstat_shim);
        ADD("access", ret0_shim);
        ADD("mkdir", mkdir);
        ADD("rmdir", rmdir);
        ADD("unlink", unlink);
        ADD("remove", remove);
        ADD("rename", rename);
        ADD("opendir", opendir);
        ADD("readdir", readdir);
        ADD("closedir", closedir);
        ADD("chdir", chdir);
        ADD("getcwd", getcwd);

        /* Math */
        ADD("acos", acos);   ADD("acosf", acosf);
        ADD("asin", asin);   ADD("asinf", asinf);
        ADD("atan", atan);   ADD("atanf", atanf);
        ADD("atan2", atan2); ADD("atan2f", atan2f);
        ADD("cos", cos);     ADD("cosf", cosf);
        ADD("sin", sin);     ADD("sinf", sinf);
        ADD("sinhf", sinhf);
        ADD("tan", tan);     ADD("tanf", tanf);
        ADD("exp", exp);     ADD("expf", expf);
        ADD("log", log);     ADD("logf", logf);
        ADD("log10", log10); ADD("log10f", log10f);
        ADD("pow", pow);     ADD("powf", powf);
        ADD("sqrt", sqrt);   ADD("sqrtf", sqrtf);
        ADD("ceil", ceil);   ADD("ceilf", ceilf);
        ADD("floor", floor); ADD("floorf", floorf);
        ADD("fmod", fmod);   ADD("fmodf", fmodf);
        ADD("cbrtf", cbrtf);
        ADD("frexp", frexp);
        ADD("ldexp", ldexp);
        ADD("modf", modf);
        ADD("hypot", hypot);
        ADD("rint", rint);
        ADD("lrint", lrint);
        ADD("lrintf", lrintf);
        ADD("trunc", trunc);
        ADD("scalbn", scalbn);
        ADD("scalbnf", scalbnf);

        /* Time & process */
        ADD("time", time);
        ADD("gettimeofday", gettimeofday);
        ADD("clock_gettime", clock_gettime_shim);
        ADD("nanosleep", nanosleep);
        ADD("gmtime", gmtime);
        ADD("gmtime_r", gmtime_r);
        ADD("localtime_r", localtime_r);
        ADD("mktime", mktime);
        ADD("strftime", strftime);
        ADD("abort", abort_shim);
        ADD("exit", exit_shim);
        ADD("_exit", exit_shim);
        ADD("getenv", getenv);
        ADD("setenv", setenv);
        ADD("setlocale", setlocale);
        ADD("rand", rand);
        ADD("lrand48", lrand48);
        ADD("srand48", srand48);
        ADD("getpid", ret0_shim);
        ADD("geteuid", ret0_shim);
        ADD("sysconf", ret0_shim);
        ADD("sched_yield", sched_yield);
        ADD("setjmp", setjmp);
        ADD("longjmp", longjmp);

        /* pthreads & semaphores */
        ADD("pthread_create", pthread_create_shim);
        ADD("pthread_join", pthread_join_shim);
        ADD("pthread_detach", pthread_detach_shim);
        ADD("pthread_exit", pthread_exit);
        ADD("pthread_self", pthread_self_shim);
        ADD("pthread_equal", pthread_equal_shim);
        ADD("pthread_once", pthread_once_shim);
        ADD("pthread_key_create", pthread_key_create_shim);
        ADD("pthread_key_delete", pthread_key_delete_shim);
        ADD("pthread_getspecific", pthread_getspecific_shim);
        ADD("pthread_setspecific", pthread_setspecific_shim);
        ADD("pthread_attr_init", pthread_attr_init_shim);
        ADD("pthread_attr_destroy", pthread_attr_destroy_shim);
        ADD("pthread_attr_setdetachstate", pthread_attr_setdetachstate_shim);
        ADD("pthread_attr_setstacksize", pthread_attr_setstacksize_shim);
        ADD("pthread_mutex_init", pthread_mutex_init_shim);
        ADD("pthread_mutex_destroy", pthread_mutex_destroy_shim);
        ADD("pthread_mutex_lock", pthread_mutex_lock_shim);
        ADD("pthread_mutex_trylock", pthread_mutex_trylock_shim);
        ADD("pthread_mutex_unlock", pthread_mutex_unlock_shim);
        ADD("pthread_mutexattr_init", pthread_mutexattr_init_shim);
        ADD("pthread_mutexattr_destroy", pthread_mutexattr_destroy_shim);
        ADD("pthread_mutexattr_settype", pthread_mutexattr_settype_shim);
        ADD("pthread_cond_init", pthread_cond_init_shim);
        ADD("pthread_cond_destroy", pthread_cond_destroy_shim);
        ADD("pthread_cond_wait", pthread_cond_wait_shim);
        ADD("pthread_cond_timedwait", pthread_cond_timedwait_shim);
        ADD("pthread_cond_signal", pthread_cond_signal_shim);
        ADD("pthread_cond_broadcast", pthread_cond_broadcast_shim);
        ADD("sem_init", sem_init_shim);
        ADD("sem_destroy", sem_destroy_shim);
        ADD("sem_wait", sem_wait_shim);
        ADD("sem_trywait", sem_trywait_shim);
        ADD("sem_post", sem_post_shim);
        ADD("sem_getvalue", sem_getvalue_shim);

        /* dlopen */
        ADD("dlopen", dlopen_shim);
        ADD("dlsym", dlsym_shim);
        ADD("dlclose", dlclose_shim);
        ADD("dlerror", dlerror_shim);

        /* Android NDK */
        ADD("ANativeWindow_fromSurface", ANativeWindow_fromSurface_shim);
        ADD("ANativeWindow_getWidth", ANativeWindow_getWidth_shim);
        ADD("ANativeWindow_getHeight", ANativeWindow_getHeight_shim);
        ADD("ANativeWindow_setBuffersGeometry", ANativeWindow_setBuffersGeometry_shim);
        ADD("ANativeWindow_release", ANativeWindow_release_shim);
        ADD("ALooper_forThread", ALooper_forThread_shim);
        ADD("ALooper_prepare", ALooper_prepare_shim);
        ADD("ALooper_pollAll", ALooper_pollAll_shim);
        ADD("ASensorManager_getInstance", ASensorManager_getInstance_shim);
        ADD("ASensorManager_getSensorList", ASensorManager_getSensorList_shim);
        ADD("ASensorManager_createEventQueue", ASensorManager_createEventQueue_shim);
        ADD("ASensorManager_destroyEventQueue", ASensorManager_destroyEventQueue_shim);
        ADD("ASensorEventQueue_enableSensor", ASensorEventQueue_enableSensor_shim);
        ADD("ASensorEventQueue_disableSensor", ASensorEventQueue_disableSensor_shim);
        ADD("ASensorEventQueue_getEvents", ASensorEventQueue_getEvents_shim);
        ADD("ASensor_getName", ASensor_getName_shim);
        ADD("ASensor_getType", ASensor_getType_shim);

        /* OpenSLES stubs */
        ADD("slCreateEngine", slCreateEngine_shim);
        ADD("SL_IID_ANDROIDCONFIGURATION", &g_sl_iid_dummy);
        ADD("SL_IID_ANDROIDSIMPLEBUFFERQUEUE", &g_sl_iid_dummy);
        ADD("SL_IID_ENGINE", &g_sl_iid_dummy);
        ADD("SL_IID_PLAY", &g_sl_iid_dummy);
        ADD("SL_IID_RECORD", &g_sl_iid_dummy);
        ADD("SL_IID_VOLUME", &g_sl_iid_dummy);

        /* Network / process stubs (Level Devil is offline) */
        ADD("socket", ret_neg1_shim);
        ADD("connect", ret_neg1_shim);
        ADD("bind", ret_neg1_shim);
        ADD("listen", ret_neg1_shim);
        ADD("accept", ret_neg1_shim);
        ADD("send", ret_neg1_shim);
        ADD("sendto", ret_neg1_shim);
        ADD("recv", ret_neg1_shim);
        ADD("recvfrom", ret_neg1_shim);
        ADD("setsockopt", ret_neg1_shim);
        ADD("getsockopt", ret_neg1_shim);
        ADD("shutdown", ret0_shim);
        ADD("select", ret0_shim);
        ADD("poll", ret0_shim);
        ADD("fork", ret_neg1_shim);
        ADD("execvp", ret_neg1_shim);
        ADD("waitpid", ret_neg1_shim);
        ADD("pipe", ret_neg1_shim);
        ADD("dup2", ret_neg1_shim);
        ADD("system", ret_neg1_shim);
        ADD("mmap", mmap_shim);
        ADD("munmap", munmap_shim);
        ADD("memmem", memmem_shim);
        ADD("basename", basename_shim);
        ADD("realpath", realpath_shim);
        ADD("gai_strerror", gai_strerror_shim);
        ADD("environ", &g_dummy_environ);
        ADD("fcntl", ret0_shim);
        ADD("ioctl", ret_neg1_shim);
        ADD("readlink", ret_neg1_shim);
        ADD("gethostname", ret_neg1_shim);
        ADD("getpeername", ret_neg1_shim);
        ADD("getsockname", ret_neg1_shim);
        ADD("getaddrinfo", ret_neg1_shim);
        ADD("freeaddrinfo", ret0_shim);
        ADD("gethostbyname_r", ret_neg1_shim);
        ADD("gethostbyaddr", ret0_shim);
        ADD("inet_addr", ret_neg1_shim);
        ADD("inet_ntoa", ret0_shim);
        ADD("inet_ntop", ret0_shim);
        ADD("inet_pton", ret0_shim);
        ADD("signal", ret0_shim);
        ADD("sigaction", ret0_shim);
        ADD("sigemptyset", ret0_shim);
        ADD("sigaddset", ret0_shim);
        ADD("sigsetjmp", ret0_shim);
        ADD("siglongjmp", ret0_shim);
        ADD("pthread_sigmask", ret0_shim);
        ADD("pthread_getschedparam", ret0_shim);
        ADD("pthread_setschedparam", ret0_shim);
        ADD("sched_get_priority_min", ret0_shim);
        ADD("sched_get_priority_max", ret0_shim);
        ADD("alarm", ret0_shim);
        ADD("raise", ret0_shim);
        ADD("strerror_r", ret0_shim);
        ADD("getpwuid", ret0_shim);
        ADD("times", ret0_shim);

        /* Append vitaGL shims */
        int gl_count = 0;
        so_default_dynlib *gl_tbl = get_gl_dynlib(&gl_count);
        for (int i = 0; i < gl_count; i++) {
            add_sym(gl_tbl[i].symbol, gl_tbl[i].func);
        }
    }
    *out_count = g_dynlib_count;
    return g_dynlib;
}
