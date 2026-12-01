#include "jni_bridge.h"
#include "debug.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Minimal binary-compatible JNIEnv / JavaVM table for diagnostic boot */
typedef int32_t jint;
typedef int64_t jlong;
typedef uint8_t jboolean;
typedef void *jobject;
typedef void *jclass;
typedef void *jstring;
typedef void *jmethodID;
typedef void *jfieldID;

static void *g_env_vtable[232];
static void *g_env_ptr = g_env_vtable;

static void *g_vm_vtable[8];
static void *g_vm_ptr = g_vm_vtable;

static jint jni_GetVersion(void *env) { (void)env; return 0x00010006; }

static jclass jni_FindClass(void *env, const char *name) {
    (void)env;
    dbg_log("[JNI] FindClass('%s')\n", name ? name : "null");
    return (jclass)strdup(name ? name : "unknown");
}

static jmethodID jni_GetMethodID(void *env, jclass cls, const char *name, const char *sig) {
    (void)env;
    dbg_log("[JNI] GetMethodID(%s, '%s', '%s')\n", cls ? (char *)cls : "?", name ? name : "?", sig ? sig : "?");
    return (jmethodID)strdup(name ? name : "method");
}

static jmethodID jni_GetStaticMethodID(void *env, jclass cls, const char *name, const char *sig) {
    (void)env;
    dbg_log("[JNI] GetStaticMethodID(%s, '%s', '%s')\n", cls ? (char *)cls : "?", name ? name : "?", sig ? sig : "?");
    return (jmethodID)strdup(name ? name : "static_method");
}

static jfieldID jni_GetFieldID(void *env, jclass cls, const char *name, const char *sig) {
    (void)env;
    dbg_log("[JNI] GetFieldID(%s, '%s', '%s')\n", cls ? (char *)cls : "?", name ? name : "?", sig ? sig : "?");
    return (jfieldID)strdup(name ? name : "field");
}

static jfieldID jni_GetStaticFieldID(void *env, jclass cls, const char *name, const char *sig) {
    (void)env;
    dbg_log("[JNI] GetStaticFieldID(%s, '%s', '%s')\n", cls ? (char *)cls : "?", name ? name : "?", sig ? sig : "?");
    return (jfieldID)strdup(name ? name : "static_field");
}

static jobject jni_NewGlobalRef(void *env, jobject obj) { (void)env; return obj; }
static void jni_DeleteGlobalRef(void *env, jobject obj) { (void)env; (void)obj; }
static void jni_DeleteLocalRef(void *env, jobject obj) { (void)env; (void)obj; }
static jint jni_PushLocalFrame(void *env, jint cap) { (void)env; (void)cap; return 0; }
static jobject jni_PopLocalFrame(void *env, jobject res) { (void)env; return res; }
static jboolean jni_ExceptionCheck(void *env) { (void)env; return 0; }
static jobject jni_ExceptionOccurred(void *env) { (void)env; return NULL; }
static void jni_ExceptionClear(void *env) { (void)env; }

static jstring jni_NewStringUTF(void *env, const char *utf) {
    (void)env;
    return (jstring)strdup(utf ? utf : "");
}

static const char *jni_GetStringUTFChars(void *env, jstring str, jboolean *isCopy) {
    (void)env;
    if (isCopy) *isCopy = 0;
    return str ? (const char *)str : "";
}

static void jni_ReleaseStringUTFChars(void *env, jstring str, const char *chars) {
    (void)env; (void)str; (void)chars;
}

static jint jni_GetStringUTFLength(void *env, jstring str) {
    (void)env;
    return str ? (jint)strlen((const char *)str) : 0;
}

static jint jni_RegisterNatives(void *env, jclass cls, const void *methods, jint nMethods) {
    (void)env; (void)methods;
    dbg_log("[JNI] RegisterNatives(%s, count=%d)\n", cls ? (char *)cls : "?", nMethods);
    return 0;
}

static jobject jni_CallObjectMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallObjectMethod('%s')\n", mid ? (char *)mid : "?");
    return NULL;
}

static jint jni_CallIntMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallIntMethod('%s')\n", mid ? (char *)mid : "?");
    return 0;
}

static jboolean jni_CallBooleanMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallBooleanMethod('%s')\n", mid ? (char *)mid : "?");
    return 0;
}

static void jni_CallVoidMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallVoidMethod('%s')\n", mid ? (char *)mid : "?");
}

static jobject jni_CallStaticObjectMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticObjectMethod('%s')\n", mid ? (char *)mid : "?");
    return NULL;
}

static jint jni_CallStaticIntMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticIntMethod('%s')\n", mid ? (char *)mid : "?");
    return 0;
}

static jboolean jni_CallStaticBooleanMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticBooleanMethod('%s')\n", mid ? (char *)mid : "?");
    return 0;
}

static void jni_CallStaticVoidMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticVoidMethod('%s')\n", mid ? (char *)mid : "?");
}

static jint jni_unimpl(void) {
    dbg_log("[JNI] Unimplemented JNIEnv slot called\n");
    return 0;
}

/* JavaVM methods */
static jint vm_DestroyJavaVM(void *vm) { (void)vm; return 0; }
static jint vm_AttachCurrentThread(void *vm, void **penv, void *args) {
    (void)vm; (void)args;
    if (penv) *penv = &g_env_ptr;
    return 0;
}
static jint vm_DetachCurrentThread(void *vm) { (void)vm; return 0; }
static jint vm_GetEnv(void *vm, void **penv, jint version) {
    (void)vm; (void)version;
    if (penv) *penv = &g_env_ptr;
    return 0;
}

static int g_inited = 0;

static void jni_init_tables(void) {
    if (g_inited) return;
    g_inited = 1;

    for (int i = 0; i < 232; i++) g_env_vtable[i] = (void *)jni_unimpl;

    g_env_vtable[4]   = (void *)jni_GetVersion;
    g_env_vtable[6]   = (void *)jni_FindClass;
    g_env_vtable[15]  = (void *)jni_ExceptionOccurred;
    g_env_vtable[17]  = (void *)jni_ExceptionClear;
    g_env_vtable[19]  = (void *)jni_PushLocalFrame;
    g_env_vtable[20]  = (void *)jni_PopLocalFrame;
    g_env_vtable[21]  = (void *)jni_NewGlobalRef;
    g_env_vtable[22]  = (void *)jni_DeleteGlobalRef;
    g_env_vtable[23]  = (void *)jni_DeleteLocalRef;
    g_env_vtable[33]  = (void *)jni_GetMethodID;
    g_env_vtable[34]  = (void *)jni_CallObjectMethod;
    g_env_vtable[37]  = (void *)jni_CallBooleanMethod;
    g_env_vtable[49]  = (void *)jni_CallIntMethod;
    g_env_vtable[61]  = (void *)jni_CallVoidMethod;
    g_env_vtable[94]  = (void *)jni_GetFieldID;
    g_env_vtable[113] = (void *)jni_GetStaticMethodID;
    g_env_vtable[114] = (void *)jni_CallStaticObjectMethod;
    g_env_vtable[117] = (void *)jni_CallStaticBooleanMethod;
    g_env_vtable[129] = (void *)jni_CallStaticIntMethod;
    g_env_vtable[141] = (void *)jni_CallStaticVoidMethod;
    g_env_vtable[144] = (void *)jni_GetStaticFieldID;
    g_env_vtable[167] = (void *)jni_NewStringUTF;
    g_env_vtable[168] = (void *)jni_GetStringUTFLength;
    g_env_vtable[169] = (void *)jni_GetStringUTFChars;
    g_env_vtable[170] = (void *)jni_ReleaseStringUTFChars;
    g_env_vtable[215] = (void *)jni_RegisterNatives;
    g_env_vtable[228] = (void *)jni_ExceptionCheck;

    g_vm_vtable[3] = (void *)vm_DestroyJavaVM;
    g_vm_vtable[4] = (void *)vm_AttachCurrentThread;
    g_vm_vtable[5] = (void *)vm_DetachCurrentThread;
    g_vm_vtable[6] = (void *)vm_GetEnv;
    g_vm_vtable[7] = (void *)vm_AttachCurrentThread;
}

void *jni_get_vm(void) {
    jni_init_tables();
    return &g_vm_ptr;
}

void *jni_get_env(void) {
    jni_init_tables();
    return &g_env_ptr;
}

void *jni_new_string(const char *s) {
    return jni_NewStringUTF(jni_get_env(), s);
}
