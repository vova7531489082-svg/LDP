#ifndef LD_BIONIC_PTHREAD_H
#define LD_BIONIC_PTHREAD_H

typedef struct {
    int detachstate;
    size_t stacksize;
} bionic_attr_t;

typedef struct {
    void *(*fn)(void *);
    void *arg;
    int slot;
} thr_start_t;

#define MAX_BIONIC_THREADS 128
#define MAX_BIONIC_KEYS    128

static pthread_mutex_t g_shim_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_thr_table[MAX_BIONIC_THREADS];
static int g_thr_used[MAX_BIONIC_THREADS];
static pthread_key_t g_key_table[MAX_BIONIC_KEYS];
static int g_key_used[MAX_BIONIC_KEYS];

static pthread_mutex_t *bionic_get_mutex(uintptr_t *m) {
    if (!m) return NULL;
    uintptr_t v = *m;
    if (v < 0x10000) {
        pthread_mutex_lock(&g_shim_mtx);
        v = *m;
        if (v < 0x10000) {
            pthread_mutex_t *real = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
            pthread_mutexattr_t a;
            pthread_mutexattr_init(&a);
            if (v == 0x4000) pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
            else if (v == 0x8000) pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK);
            else pthread_mutexattr_settype(&a, PTHREAD_MUTEX_NORMAL);
            pthread_mutex_init(real, &a);
            pthread_mutexattr_destroy(&a);
            *m = (uintptr_t)real;
            v = *m;
        }
        pthread_mutex_unlock(&g_shim_mtx);
    }
    return (pthread_mutex_t *)v;
}

static int pthread_mutexattr_init_shim(int *attr) {
    if (attr) *attr = 0;
    return 0;
}
static int pthread_mutexattr_destroy_shim(int *attr) {
    (void)attr;
    return 0;
}
static int pthread_mutexattr_settype_shim(int *attr, int type) {
    if (attr) *attr = type;
    return 0;
}

static int pthread_mutex_init_shim(uintptr_t *m, const int *attr) {
    if (!m) return EINVAL;
    pthread_mutex_t *real = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    if (!real) return ENOMEM;
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    int t = attr ? (*attr & 0xF) : 0;
    if (t == 1) pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    else if (t == 2) pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK);
    else pthread_mutexattr_settype(&a, PTHREAD_MUTEX_NORMAL);
    int r = pthread_mutex_init(real, &a);
    pthread_mutexattr_destroy(&a);
    *m = (uintptr_t)real;
    return r;
}

static int pthread_mutex_destroy_shim(uintptr_t *m) {
    if (!m || *m < 0x10000) return 0;
    pthread_mutex_t *real = (pthread_mutex_t *)(*m);
    int r = pthread_mutex_destroy(real);
    free(real);
    *m = 0;
    return r;
}
static int pthread_mutex_lock_shim(uintptr_t *m) {
    pthread_mutex_t *real = bionic_get_mutex(m);
    return real ? pthread_mutex_lock(real) : EINVAL;
}
static int pthread_mutex_trylock_shim(uintptr_t *m) {
    pthread_mutex_t *real = bionic_get_mutex(m);
    return real ? pthread_mutex_trylock(real) : EINVAL;
}
static int pthread_mutex_unlock_shim(uintptr_t *m) {
    pthread_mutex_t *real = bionic_get_mutex(m);
    return real ? pthread_mutex_unlock(real) : EINVAL;
}

static pthread_cond_t *bionic_get_cond(uintptr_t *c) {
    if (!c) return NULL;
    uintptr_t v = *c;
    if (v < 0x10000) {
        pthread_mutex_lock(&g_shim_mtx);
        v = *c;
        if (v < 0x10000) {
            pthread_cond_t *real = (pthread_cond_t *)malloc(sizeof(pthread_cond_t));
            pthread_cond_init(real, NULL);
            *c = (uintptr_t)real;
            v = *c;
        }
        pthread_mutex_unlock(&g_shim_mtx);
    }
    return (pthread_cond_t *)v;
}

static int pthread_cond_init_shim(uintptr_t *c, const void *attr) {
    (void)attr;
    if (!c) return EINVAL;
    pthread_cond_t *real = (pthread_cond_t *)malloc(sizeof(pthread_cond_t));
    if (!real) return ENOMEM;
    int r = pthread_cond_init(real, NULL);
    *c = (uintptr_t)real;
    return r;
}
static int pthread_cond_destroy_shim(uintptr_t *c) {
    if (!c || *c < 0x10000) return 0;
    pthread_cond_t *real = (pthread_cond_t *)(*c);
    int r = pthread_cond_destroy(real);
    free(real);
    *c = 0;
    return r;
}
static int pthread_cond_wait_shim(uintptr_t *c, uintptr_t *m) {
    return pthread_cond_wait(bionic_get_cond(c), bionic_get_mutex(m));
}
static int pthread_cond_timedwait_shim(uintptr_t *c, uintptr_t *m, const struct timespec *ts) {
    return pthread_cond_timedwait(bionic_get_cond(c), bionic_get_mutex(m), ts);
}
static int pthread_cond_signal_shim(uintptr_t *c) {
    return pthread_cond_signal(bionic_get_cond(c));
}
static int pthread_cond_broadcast_shim(uintptr_t *c) {
    return pthread_cond_broadcast(bionic_get_cond(c));
}

static int pthread_once_shim(volatile int *once_ctrl, void (*init_fn)(void)) {
    if (!once_ctrl || !init_fn) return EINVAL;
    if (*once_ctrl == 2) return 0;
    pthread_mutex_lock(&g_shim_mtx);
    if (*once_ctrl == 0) {
        *once_ctrl = 1;
        pthread_mutex_unlock(&g_shim_mtx);
        init_fn();
        pthread_mutex_lock(&g_shim_mtx);
        *once_ctrl = 2;
        pthread_mutex_unlock(&g_shim_mtx);
        return 0;
    }
    pthread_mutex_unlock(&g_shim_mtx);
    while (*once_ctrl == 1) sched_yield();
    return 0;
}

static int pthread_attr_init_shim(bionic_attr_t *a) {
    if (a) { a->detachstate = 0; a->stacksize = 1024 * 1024; }
    return 0;
}
static int pthread_attr_destroy_shim(bionic_attr_t *a) { (void)a; return 0; }
static int pthread_attr_setdetachstate_shim(bionic_attr_t *a, int s) {
    if (a) a->detachstate = s;
    return 0;
}
static int pthread_attr_setstacksize_shim(bionic_attr_t *a, size_t sz) {
    if (a) a->stacksize = sz;
    return 0;
}

static void *bionic_thr_trampoline(void *p) {
    thr_start_t st = *(thr_start_t *)p;
    free(p);
    pthread_mutex_lock(&g_shim_mtx);
    if (st.slot >= 0 && st.slot < MAX_BIONIC_THREADS) {
        g_thr_table[st.slot] = pthread_self();
        g_thr_used[st.slot] = 1;
    }
    pthread_mutex_unlock(&g_shim_mtx);
    return st.fn(st.arg);
}

static int pthread_create_shim(uintptr_t *tid, const bionic_attr_t *ba, void *(*fn)(void *), void *arg) {
    pthread_mutex_lock(&g_shim_mtx);
    int slot = -1;
    for (int i = 0; i < MAX_BIONIC_THREADS; i++) {
        if (!g_thr_used[i]) { g_thr_used[i] = 1; slot = i; break; }
    }
    pthread_mutex_unlock(&g_shim_mtx);
    if (slot < 0) return EAGAIN;

    thr_start_t *st = (thr_start_t *)malloc(sizeof(thr_start_t));
    st->fn = fn; st->arg = arg; st->slot = slot;

    pthread_attr_t real_attr;
    pthread_attr_init(&real_attr);
    size_t stksz = (ba && ba->stacksize > 1024 * 1024) ? ba->stacksize : (1024 * 1024);
    pthread_attr_setstacksize(&real_attr, stksz);
    if (ba && ba->detachstate == 1) pthread_attr_setdetachstate(&real_attr, PTHREAD_CREATE_DETACHED);

    pthread_t real_tid;
    int r = pthread_create(&real_tid, &real_attr, bionic_thr_trampoline, st);
    pthread_attr_destroy(&real_attr);
    if (r != 0) {
        free(st);
        pthread_mutex_lock(&g_shim_mtx);
        g_thr_used[slot] = 0;
        pthread_mutex_unlock(&g_shim_mtx);
        return r;
    }
    pthread_mutex_lock(&g_shim_mtx);
    g_thr_table[slot] = real_tid;
    pthread_mutex_unlock(&g_shim_mtx);
    if (tid) *tid = (uintptr_t)(slot + 1);
    dbg_log("[PTHREAD] create slot=%d fn=0x%08X\n", slot + 1, (unsigned)(uintptr_t)fn);
    return 0;
}

static uintptr_t pthread_self_shim(void) {
    pthread_t cur = pthread_self();
    pthread_mutex_lock(&g_shim_mtx);
    for (int i = 0; i < MAX_BIONIC_THREADS; i++) {
        if (g_thr_used[i] && pthread_equal(g_thr_table[i], cur)) {
            pthread_mutex_unlock(&g_shim_mtx);
            return (uintptr_t)(i + 1);
        }
    }
    for (int i = 0; i < MAX_BIONIC_THREADS; i++) {
        if (!g_thr_used[i]) {
            g_thr_used[i] = 1;
            g_thr_table[i] = cur;
            pthread_mutex_unlock(&g_shim_mtx);
            return (uintptr_t)(i + 1);
        }
    }
    pthread_mutex_unlock(&g_shim_mtx);
    return 1;
}

static int pthread_equal_shim(uintptr_t a, uintptr_t b) { return a == b; }

static int pthread_join_shim(uintptr_t tid, void **retval) {
    int slot = (int)tid - 1;
    if (slot < 0 || slot >= MAX_BIONIC_THREADS || !g_thr_used[slot]) return EINVAL;
    pthread_t real_tid = g_thr_table[slot];
    int r = pthread_join(real_tid, retval);
    pthread_mutex_lock(&g_shim_mtx);
    g_thr_used[slot] = 0;
    pthread_mutex_unlock(&g_shim_mtx);
    return r;
}

static int pthread_detach_shim(uintptr_t tid) {
    int slot = (int)tid - 1;
    if (slot < 0 || slot >= MAX_BIONIC_THREADS || !g_thr_used[slot]) return EINVAL;
    return pthread_detach(g_thr_table[slot]);
}

static int pthread_key_create_shim(int *key, void (*dtor)(void *)) {
    pthread_mutex_lock(&g_shim_mtx);
    for (int i = 0; i < MAX_BIONIC_KEYS; i++) {
        if (!g_key_used[i]) {
            int r = pthread_key_create(&g_key_table[i], dtor);
            if (r == 0) { g_key_used[i] = 1; if (key) *key = i; }
            pthread_mutex_unlock(&g_shim_mtx);
            return r;
        }
    }
    pthread_mutex_unlock(&g_shim_mtx);
    return EAGAIN;
}
static int pthread_key_delete_shim(int key) {
    if (key < 0 || key >= MAX_BIONIC_KEYS || !g_key_used[key]) return EINVAL;
    int r = pthread_key_delete(g_key_table[key]);
    g_key_used[key] = 0;
    return r;
}
static void *pthread_getspecific_shim(int key) {
    if (key < 0 || key >= MAX_BIONIC_KEYS || !g_key_used[key]) return NULL;
    return pthread_getspecific(g_key_table[key]);
}
static int pthread_setspecific_shim(int key, const void *val) {
    if (key < 0 || key >= MAX_BIONIC_KEYS || !g_key_used[key]) return EINVAL;
    return pthread_setspecific(g_key_table[key], val);
}

static sem_t *bionic_get_sem(uintptr_t *s) {
    if (!s) return NULL;
    if (*s < 0x10000) {
        pthread_mutex_lock(&g_shim_mtx);
        if (*s < 0x10000) {
            sem_t *real = (sem_t *)malloc(sizeof(sem_t));
            sem_init(real, 0, 0);
            *s = (uintptr_t)real;
        }
        pthread_mutex_unlock(&g_shim_mtx);
    }
    return (sem_t *)(*s);
}
static int sem_init_shim(uintptr_t *s, int pshared, unsigned int val) {
    if (!s) return -1;
    sem_t *real = (sem_t *)malloc(sizeof(sem_t));
    if (!real) return -1;
    int r = sem_init(real, pshared, val);
    *s = (uintptr_t)real;
    return r;
}
static int sem_destroy_shim(uintptr_t *s) {
    if (!s || *s < 0x10000) return 0;
    sem_t *real = (sem_t *)(*s);
    int r = sem_destroy(real);
    free(real);
    *s = 0;
    return r;
}
static int sem_wait_shim(uintptr_t *s) { return sem_wait(bionic_get_sem(s)); }
static int sem_trywait_shim(uintptr_t *s) { return sem_trywait(bionic_get_sem(s)); }
static int sem_post_shim(uintptr_t *s) { return sem_post(bionic_get_sem(s)); }
static int sem_getvalue_shim(uintptr_t *s, int *v) { return sem_getvalue(bionic_get_sem(s), v); }

static int clock_gettime_shim(int clk_id, struct timespec *tp) {
    clockid_t real_id = (clk_id == 0) ? CLOCK_REALTIME : CLOCK_MONOTONIC;
    int r = clock_gettime(real_id, tp);
    if (r != 0 && real_id != CLOCK_REALTIME) r = clock_gettime(CLOCK_REALTIME, tp);
    return r;
}

#endif
