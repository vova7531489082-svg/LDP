#include "debug.h"
#include "so_util.h"
#include "bionic_shims.h"
#include "jni_bridge.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <vitaGL.h>
#include <stdio.h>
#include <string.h>

const unsigned char __attribute__((used)) g_velf_seg0_pad[0x2500] = { 1 };
int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;

static so_module g_lime_mod;
static so_module g_app_mod;

typedef int (*JNI_OnLoad_t)(void *vm, void *reserved);
typedef int (*SDL_nativeSetupJNI_t)(void *env, void *cls);
typedef void (*SDL_nativeSetScreenResolution_t)(void *env, void *cls, int sw, int sh, int dw, int dh, int fmt, float rate);
typedef int (*SDL_nativeRunMain_t)(void *env, void *cls, void *library, void *function, void *args);

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;

    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    dbg_init();
    dbg_log("[BOOT] Checking required files in %s\n", DATA_PATH);

    const char *lime_path = DATA_PATH "/liblime.so";
    const char *app_path  = DATA_PATH "/libApplicationMain.so";
    const char *man_path  = DATA_PATH "/assets/manifest/default.json";

    if (!file_exists(lime_path) || !file_exists(app_path) || !file_exists(man_path)) {
        dbg_log("[ERR] Missing game files!\n");
        dbg_log("  liblime.so: %s\n", file_exists(lime_path) ? "OK" : "MISSING");
        dbg_log("  libApplicationMain.so: %s\n", file_exists(app_path) ? "OK" : "MISSING");
        dbg_log("  assets/manifest/default.json: %s\n", file_exists(man_path) ? "OK" : "MISSING");
        dbg_close();
        sceKernelExitProcess(0);
        return 0;
    }

    dbg_log("[BOOT] Loading liblime.so...\n");
    if (so_file_load(&g_lime_mod, lime_path, 0) < 0) {
        dbg_log("[ERR] Failed to load liblime.so\n");
        dbg_close();
        sceKernelExitProcess(0);
        return 0;
    }

    dbg_log("[BOOT] Loading libApplicationMain.so...\n");
    if (so_file_load(&g_app_mod, app_path, 0) < 0) {
        dbg_log("[ERR] Failed to load libApplicationMain.so\n");
        dbg_close();
        sceKernelExitProcess(0);
        return 0;
    }

    dbg_log("[BOOT] Initializing vitaGL...\n");
    vglInitExtended(0, 960, 544, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    vglUseExtraMem(GL_TRUE);

    int dyn_count = 0;
    so_default_dynlib *dyn = get_bionic_dynlib(&dyn_count);

    so_resolve(&g_lime_mod, dyn, dyn_count, 0);
    so_resolve(&g_app_mod, dyn, dyn_count, 0);

    so_flush_caches(&g_lime_mod);
    so_flush_caches(&g_app_mod);

    so_initialize(&g_lime_mod);
    so_initialize(&g_app_mod);

    void *vm = jni_get_vm();
    void *env = jni_get_env();

    JNI_OnLoad_t jni_onload = (JNI_OnLoad_t)so_symbol(&g_lime_mod, "JNI_OnLoad");
    if (jni_onload) {
        dbg_log("[BOOT] Calling JNI_OnLoad...\n");
        int ver = jni_onload(vm, NULL);
        dbg_log("[BOOT] JNI_OnLoad returned 0x%X\n", ver);
    }

    SDL_nativeSetupJNI_t setup_jni = (SDL_nativeSetupJNI_t)so_symbol(&g_lime_mod, "Java_org_libsdl_app_SDLActivity_nativeSetupJNI");
    if (setup_jni) {
        dbg_log("[BOOT] Calling SDLActivity_nativeSetupJNI...\n");
        setup_jni(env, NULL);
    }

    SDL_nativeSetScreenResolution_t set_res = (SDL_nativeSetScreenResolution_t)so_symbol(&g_lime_mod, "Java_org_libsdl_app_SDLActivity_nativeSetScreenResolution");
    if (set_res) {
        dbg_log("[BOOT] Calling nativeSetScreenResolution(960, 544)...\n");
        set_res(env, NULL, 960, 544, 960, 544, 0, 60.0f);
    }

    SDL_nativeRunMain_t run_main = (SDL_nativeRunMain_t)so_symbol(&g_lime_mod, "Java_org_libsdl_app_SDLActivity_nativeRunMain");
    if (run_main) {
        dbg_log("[BOOT] Calling SDLActivity_nativeRunMain...\n");
        so_dump_exports(&g_app_mod);
        const char *entry = "SDL_main";
        if (so_symbol(&g_app_mod, "SDL_main")) entry = "SDL_main";
        else if (so_symbol(&g_app_mod, "hxcpp_main")) entry = "hxcpp_main";
        else if (so_symbol(&g_app_mod, "main")) entry = "main";
        else if (so_symbol(&g_app_mod, "hxRunLibrary")) entry = "hxRunLibrary";
        dbg_log("[BOOT] Entry in libApplicationMain.so: '%s'\n", entry);
        run_main(env, NULL, jni_new_string("libApplicationMain.so"), jni_new_string(entry), NULL);
    } else {
        dbg_log("[ERR] SDLActivity_nativeRunMain not found!\n");
    }

    dbg_log("[BOOT] Main returned cleanly.\n");
    dbg_close();
    sceKernelExitProcess(0);
    return 0;
}
