// A simplified version of NeighTools' UnityDoorstop, allowing mod loaders
// like BepInEx to be loaded into Unity games.
//
// SPDX-License-Identifier: CC0
// https://github.com/NeighTools/UnityDoorstop
#include <stdbool.h>
#include <stdlib.h>
#include <windows.h>
#include <wchar.h>

#include <shlwapi.h>
#include <string.h>

#include "hook/table.h"
#include "util/dprintf.h"

#include "doorstop.h"
#include "mono.h"
#include "util.h"

static void * my_mono_jit_init_version(const char *root_domain_name, const char *runtime_version);
static FARPROC WINAPI hook_doorstop_GetProcAddress(HMODULE mod, LPCSTR name);
void doorstop_invoke(void *domain);

static HMODULE doorstop_mono_module;
static bool doorstop_hook_initted;
static struct unity_config unity_config;
static FARPROC (WINAPI *next_doorstop_GetProcAddress)(HMODULE mod, LPCSTR name);

static const struct hook_symbol doorstop_kernel32_syms[] = {
    {
        .name = "GetProcAddress",
        .patch = hook_doorstop_GetProcAddress,
        .link = (void **) &next_doorstop_GetProcAddress,
    }
};

static FARPROC WINAPI hook_doorstop_GetProcAddress(HMODULE mod, LPCSTR name)
{
    if (mod != NULL && mod == doorstop_mono_module &&
            ((uintptr_t) name >> 16) != 0 &&
            strcmp(name, "mono_jit_init_version") == 0) {
        return (FARPROC) my_mono_jit_init_version;
    }

    if (next_doorstop_GetProcAddress != NULL) {
        return next_doorstop_GetProcAddress(mod, name);
    }

    return NULL;
}

void doorstop_mono_hook_init(const struct unity_config *cfg, HINSTANCE module) {
    if (doorstop_hook_initted || cfg->target_assembly[0] == 0) {
        return;
    }

    doorstop_mono_module = module;
    memcpy(&unity_config, cfg, sizeof(*cfg));
    load_mono_functions(module);
    hook_table_apply(NULL, "kernel32.dll", doorstop_kernel32_syms, _countof(doorstop_kernel32_syms));
    {
        HMODULE unity_player = GetModuleHandleW(L"UnityPlayer.dll");
        if (unity_player != NULL) {
            hook_table_apply(unity_player, "kernel32.dll", doorstop_kernel32_syms, _countof(doorstop_kernel32_syms));
        }
    }

    doorstop_hook_initted = true;
}

static void * my_mono_jit_init_version(const char *root_domain_name, const char *runtime_version) {
    wchar_t *search_dirs;
    void *domain;

    dprintf("Unity: Starting Mono domain \"%s\"\n", root_domain_name);

    search_dirs = widen(mono_assembly_getrootdir());
    if (search_dirs != NULL) {
        SetEnvironmentVariableW(L"DOORSTOP_DLL_SEARCH_DIRS", search_dirs);
        free(search_dirs);
    }

    domain = mono_jit_init_version(root_domain_name, runtime_version);

    doorstop_invoke(domain);
    return domain;
}

void doorstop_invoke(void* domain) {
    if (GetEnvironmentVariableW(L"DOORSTOP_INITIALIZED", NULL, 0) != 0) {
        dprintf("Unity: Doorstop is already initialized.\n");
        return;
    }

    SetEnvironmentVariableW(L"DOORSTOP_INITIALIZED", L"TRUE");

    mono_thread_set_main(mono_thread_current());

    if (mono_domain_set_config) {
#define CONFIG_EXT L".config"

        wchar_t config_path[MAX_PATH + 8];
        DWORD config_path_len = GetModuleFileNameW(NULL, config_path, MAX_PATH);
        if (config_path_len > 0 && config_path_len < MAX_PATH) {
            config_path[config_path_len] = L'\0';
            wchar_t *folder_name = wcsdup(config_path);

            if (folder_name != NULL) {
                PathRemoveFileSpecW(folder_name);
                wmemcpy(config_path + config_path_len, CONFIG_EXT, sizeof(CONFIG_EXT) / sizeof(CONFIG_EXT[0]));

                char *config_path_n = narrow(config_path);
                char *folder_name_n = narrow(folder_name);

                if (config_path_n != NULL && folder_name_n != NULL) {
                    dprintf("Unity: Setting config paths: base dir: %s; config path: %s\n", folder_name_n, config_path_n);
                    mono_domain_set_config(domain, folder_name_n, config_path_n);
                }

                free(folder_name);
                free(config_path_n);
                free(folder_name_n);
            }
        }

#undef CONFIG_EXT
    }

    SetEnvironmentVariableW(L"DOORSTOP_INVOKE_DLL_PATH", unity_config.target_assembly);

    char *assembly_dir = mono_assembly_getrootdir();
    dprintf("Unity: Assembly directory: %s\n", assembly_dir);

    SetEnvironmentVariableA("DOORSTOP_MANAGED_FOLDER_DIR", assembly_dir);

    wchar_t app_path[MAX_PATH];
    GetModuleFileNameW(NULL, app_path, MAX_PATH);
    SetEnvironmentVariableW(L"DOORSTOP_PROCESS_PATH", app_path);

    char* dll_path = narrow(unity_config.target_assembly);

    dprintf("Unity: Loading assembly: %s\n", dll_path);

    void* assembly = mono_domain_assembly_open(domain, dll_path);

    if (!assembly) {
        dprintf("Unity: Failed to load assembly\n");
        free(dll_path);
        return;
    }

    void *image = mono_assembly_get_image(assembly);

    if (!image) {
        dprintf("Unity: Assembly image doesn't exist\n");
        free(dll_path);
        return;
    }

    // BepInEx 5.4.23 has upgrade its doorstop version,
    // which forces entrypoint to Doorstop.Entrypoint:Start

    void *desc = mono_method_desc_new("Doorstop.Entrypoint:Start", TRUE);
    void *method = mono_method_desc_search_in_image(desc, image);

    if (!method) {
        // Fallback to old entrypoint definition.
        mono_method_desc_free(desc);
        desc = mono_method_desc_new("*:Main", FALSE);
        method = mono_method_desc_search_in_image(desc, image);
    }

    if (!method) {
        dprintf("Unity: Assembly does not have a valid entrypoint.\n");
        mono_method_desc_free(desc);
        free(dll_path);
        return;
    }

    void *signature = mono_method_signature(method);
    UINT32 params = mono_signature_get_param_count(signature);
    void **args = NULL;

    if (params == 1) {
        // If there is a parameter, it's most likely a string[].
        void *args_array = mono_array_new(domain, mono_get_string_class(), 0);
        args = (void **) malloc(sizeof(void *) * 1);
        if (args != NULL) {
            args[0] = args_array;
        }
    }

    dprintf("Unity: Invoking method %p\n", method);

    void *exc = NULL;
    mono_runtime_invoke(method, NULL, args, &exc);

    if (exc) {
        dprintf("Unity: Error invoking method!\n");

        void *ex_class = mono_get_exception_class();
        void *to_string_desc = mono_method_desc_new("*:ToString()", FALSE);
        void* to_string_method = mono_method_desc_search_in_class(to_string_desc, ex_class);

        mono_method_desc_free(to_string_desc);

        if (to_string_method) {
            void* real_to_string_method = mono_object_get_virtual_method(exc, to_string_method);
            void* exc2 = NULL;
            void* str = mono_runtime_invoke(real_to_string_method, exc, NULL, &exc2);

            if (!exc2) {
                char* exc_str = mono_string_to_utf8(str);
                dprintf("Unity: Error message: %s\n", exc_str);
            }
        }
    }

    mono_method_desc_free(desc);
    free(dll_path);

    if (args) {
        free(args);
        args = NULL;
    }
}
