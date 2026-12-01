#include "jni_bridge.h"
#include "debug.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int32_t jint;
typedef int64_t jlong;
typedef float jfloat;
typedef double jdouble;
typedef uint8_t jboolean;
typedef void *jobject;
typedef void *jclass;
typedef void *jstring;
typedef void *jarray;
typedef void *jobjectArray;
typedef void *jmethodID;
typedef void *jfieldID;

static void *g_env_vtable[232];
static void *g_env_ptr = g_env_vtable;

static void *g_vm_vtable[8];
static void *g_vm_ptr = g_vm_vtable;

#define DEF_U(p, d) static jint jni_u_##p##_##d(void) { dbg_log("[JNI] UNIMPL slot #%d\n", (p)*10 + (d)); return 0; }
#define DEF_U10(p) DEF_U(p,0) DEF_U(p,1) DEF_U(p,2) DEF_U(p,3) DEF_U(p,4) \
                   DEF_U(p,5) DEF_U(p,6) DEF_U(p,7) DEF_U(p,8) DEF_U(p,9)

DEF_U10(0)  DEF_U10(1)  DEF_U10(2)  DEF_U10(3)  DEF_U10(4)
DEF_U10(5)  DEF_U10(6)  DEF_U10(7)  DEF_U10(8)  DEF_U10(9)
DEF_U10(10) DEF_U10(11) DEF_U10(12) DEF_U10(13) DEF_U10(14)
DEF_U10(15) DEF_U10(16) DEF_U10(17) DEF_U10(18) DEF_U10(19)
DEF_U10(20) DEF_U10(21) DEF_U10(22) DEF_U(23,0) DEF_U(23,1)

#define SET_U(p, d) g_env_vtable[(p)*10 + (d)] = (void *)jni_u_##p##_##d;
#define SET_U10(p) SET_U(p,0) SET_U(p,1) SET_U(p,2) SET_U(p,3) SET_U(p,4) \
                   SET_U(p,5) SET_U(p,6) SET_U(p,7) SET_U(p,8) SET_U(p,9)

static jint jni_GetVersion(void *env) { (void)env; return 0x00010006; }

static jclass jni_FindClass(void *env, const char *name) {
    (void)env;
    dbg_log("[JNI] FindClass('%s')\n", name ? name : "null");
    return (jclass)strdup(name ? name : "unknown");
}

static jint jni_ThrowNew(void *env, jclass cls, const char *msg) {
    (void)env;
    dbg_log("[JNI] ThrowNew(%s, '%s')\n", cls ? (char *)cls : "?", msg ? msg : "null");
    return 0;
}

static void jni_ExceptionDescribe(void *env) {
    (void)env;
    dbg_log("[JNI] ExceptionDescribe()\n");
}

static jclass jni_GetObjectClass(void *env, jobject obj) {
    (void)env;
    dbg_log("[JNI] GetObjectClass(%p)\n", obj);
    return (jclass)"java/lang/Object";
}

static jboolean jni_IsSameObject(void *env, jobject o1, jobject o2) {
    (void)env;
    return o1 == o2 ? 1 : 0;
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

static jint jni_GetArrayLength(void *env, jarray arr) {
    (void)env;
    dbg_log("[JNI] GetArrayLength(%p) -> 0\n", arr);
    return 0;
}

static jobject jni_GetObjectArrayElement(void *env, jobjectArray arr, jint idx) {
    (void)env; (void)arr;
    dbg_log("[JNI] GetObjectArrayElement(idx=%d) -> NULL\n", idx);
    return NULL;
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

static jfloat jni_CallFloatMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallFloatMethod('%s')\n", mid ? (char *)mid : "?");
    return 0.0f;
}

static void jni_CallVoidMethod(void *env, jobject obj, jmethodID mid, ...) {
    (void)env; (void)obj;
    dbg_log("[JNI] CallVoidMethod('%s')\n", mid ? (char *)mid : "?");
}

static jobject jni_CallStaticObjectMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    const char *m = mid ? (char *)mid : "?";
    dbg_log("[JNI] CallStaticObjectMethod('%s')\n", m);
    if (strcmp(m, "getContext") == 0) return (jobject)"android/content/Context";
    if (strcmp(m, "getNativeSurface") == 0) return (jobject)"android/view/Surface";
    if (strcmp(m, "getDisplayDPI") == 0) return (jobject)"android/util/DisplayMetrics";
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

static jfloat jni_CallStaticFloatMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticFloatMethod('%s')\n", mid ? (char *)mid : "?");
    return 0.0f;
}

static void jni_CallStaticVoidMethod(void *env, jclass cls, jmethodID mid, ...) {
    (void)env; (void)cls;
    dbg_log("[JNI] CallStaticVoidMethod('%s')\n", mid ? (char *)mid : "?");
}

static jobject jni_GetObjectField(void *env, jobject obj, jfieldID fid) {
    (void)env; (void)obj;
    dbg_log("[JNI] GetObjectField('%s')\n", fid ? (char *)fid : "?");
    return NULL;
}

static jboolean jni_GetBooleanField(void *env, jobject obj, jfieldID fid) {
    (void)env; (void)obj;
    dbg_log("[JNI] GetBooleanField('%s')\n", fid ? (char *)fid : "?");
    return 0;
}

static jint jni_GetIntField(void *env, jobject obj, jfieldID fid) {
    (void)env; (void)obj;
    dbg_log("[JNI] GetIntField('%s')\n", fid ? (char *)fid : "?");
    return 0;
}

static jfloat jni_GetFloatField(void *env, jobject obj, jfieldID fid) {
    (void)env; (void)obj;
    const char *f = fid ? (char *)fid : "?";
    dbg_log("[JNI] GetFloatField('%s')\n", f);
    if (strcmp(f, "xdpi") == 0 || strcmp(f, "ydpi") == 0) return 220.0f;
    if (strcmp(f, "density") == 0) return 1.0f;
    return 0.0f;
}

static jobject jni_GetStaticObjectField(void *env, jclass cls, jfieldID fid) {
    (void)env; (void)cls;
    dbg_log("[JNI] GetStaticObjectField('%s')\n", fid ? (char *)fid : "?");
    return NULL;
}

static jint jni_GetStaticIntField(void *env, jclass cls, jfieldID fid) {
    (void)env; (void)cls;
    dbg_log("[JNI] GetStaticIntField('%s')\n", fid ? (char *)fid : "?");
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

    SET_U10(0)  SET_U10(1)  SET_U10(2)  SET_U10(3)  SET_U10(4)
    SET_U10(5)  SET_U10(6)  SET_U10(7)  SET_U10(8)  SET_U10(9)
    SET_U10(10) SET_U10(11) SET_U10(12) SET_U10(13) SET_U10(14)
    SET_U10(15) SET_U10(16) SET_U10(17) SET_U10(18) SET_U10(19)
    SET_U10(20) SET_U10(21) SET_U10(22) SET_U(23,0) SET_U(23,1)

    g_env_vtable[4]   = (void *)jni_GetVersion;
    g_env_vtable[6]   = (void *)jni_FindClass;
    g_env_vtable[14]  = (void *)jni_ThrowNew;
    g_env_vtable[15]  = (void *)jni_ExceptionOccurred;
    g_env_vtable[16]  = (void *)jni_ExceptionDescribe;
    g_env_vtable[17]  = (void *)jni_ExceptionClear;
    g_env_vtable[19]  = (void *)jni_PushLocalFrame;
    g_env_vtable[20]  = (void *)jni_PopLocalFrame;
    g_env_vtable[21]  = (void *)jni_NewGlobalRef;
    g_env_vtable[22]  = (void *)jni_DeleteGlobalRef;
    g_env_vtable[23]  = (void *)jni_DeleteLocalRef;
    g_env_vtable[24]  = (void *)jni_IsSameObject;
    g_env_vtable[31]  = (void *)jni_GetObjectClass;
    g_env_vtable[33]  = (void *)jni_GetMethodID;
    g_env_vtable[34]  = (void *)jni_CallObjectMethod;
    g_env_vtable[35]  = (void *)jni_CallObjectMethod;
    g_env_vtable[36]  = (void *)jni_CallObjectMethod;
    g_env_vtable[37]  = (void *)jni_CallBooleanMethod;
    g_env_vtable[38]  = (void *)jni_CallBooleanMethod;
    g_env_vtable[39]  = (void *)jni_CallBooleanMethod;
    g_env_vtable[49]  = (void *)jni_CallIntMethod;
    g_env_vtable[50]  = (void *)jni_CallIntMethod;
    g_env_vtable[51]  = (void *)jni_CallIntMethod;
    g_env_vtable[55]  = (void *)jni_CallFloatMethod;
    g_env_vtable[56]  = (void *)jni_CallFloatMethod;
    g_env_vtable[57]  = (void *)jni_CallFloatMethod;
    g_env_vtable[61]  = (void *)jni_CallVoidMethod;
    g_env_vtable[62]  = (void *)jni_CallVoidMethod;
    g_env_vtable[63]  = (void *)jni_CallVoidMethod;
    g_env_vtable[94]  = (void *)jni_GetFieldID;
    g_env_vtable[95]  = (void *)jni_GetObjectField;
    g_env_vtable[96]  = (void *)jni_GetBooleanField;
    g_env_vtable[100] = (void *)jni_GetIntField;
    g_env_vtable[102] = (void *)jni_GetFloatField;
    g_env_vtable[113] = (void *)jni_GetStaticMethodID;
    g_env_vtable[114] = (void *)jni_CallStaticObjectMethod;
    g_env_vtable[115] = (void *)jni_CallStaticObjectMethod;
    g_env_vtable[116] = (void *)jni_CallStaticObjectMethod;
    g_env_vtable[117] = (void *)jni_CallStaticBooleanMethod;
    g_env_vtable[118] = (void *)jni_CallStaticBooleanMethod;
    g_env_vtable[119] = (void *)jni_CallStaticBooleanMethod;
    g_env_vtable[129] = (void *)jni_CallStaticIntMethod;
    g_env_vtable[130] = (void *)jni_CallStaticIntMethod;
    g_env_vtable[131] = (void *)jni_CallStaticIntMethod;
    g_env_vtable[135] = (void *)jni_CallStaticFloatMethod;
    g_env_vtable[136] = (void *)jni_CallStaticFloatMethod;
    g_env_vtable[137] = (void *)jni_CallStaticFloatMethod;
    g_env_vtable[141] = (void *)jni_CallStaticVoidMethod;
    g_env_vtable[142] = (void *)jni_CallStaticVoidMethod;
    g_env_vtable[143] = (void *)jni_CallStaticVoidMethod;
    g_env_vtable[144] = (void *)jni_GetStaticFieldID;
    g_env_vtable[145] = (void *)jni_GetStaticObjectField;
    g_env_vtable[150] = (void *)jni_GetStaticIntField;
    g_env_vtable[167] = (void *)jni_NewStringUTF;
    g_env_vtable[168] = (void *)jni_GetStringUTFLength;
    g_env_vtable[169] = (void *)jni_GetStringUTFChars;
    g_env_vtable[170] = (void *)jni_ReleaseStringUTFChars;
    g_env_vtable[171] = (void *)jni_GetArrayLength;
    g_env_vtable[173] = (void *)jni_GetObjectArrayElement;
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
