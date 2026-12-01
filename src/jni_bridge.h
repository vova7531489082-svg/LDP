#ifndef LD_JNI_BRIDGE_H
#define LD_JNI_BRIDGE_H

#include <stdint.h>

void *jni_get_vm(void);
void *jni_get_env(void);
void *jni_new_string(const char *s);

#endif
