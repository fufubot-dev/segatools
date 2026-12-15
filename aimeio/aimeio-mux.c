#include <windows.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

#include "aimeio/aimeio.h"

#include "util/dll-bind.h"
#include "util/dprintf.h"
#include "util/env.h"

#define AIMEIO_MUX_MAX_DLLS 16

struct aimeio_mux_dll {
    uint16_t api_version;
    HINSTANCE module;
    bool bridge;
    wchar_t path[MAX_PATH];
    HRESULT (*init)(void);
    HRESULT (*nfc_poll)(uint8_t unit_no);
    HRESULT (*nfc_get_aime_id)(uint8_t unit_no, uint8_t *luid, size_t luid_size);
    HRESULT (*nfc_get_mifare_block)(uint8_t unit_no, uint8_t *block, size_t block_size);
    HRESULT (*nfc_get_felica_id)(uint8_t unit_no, uint64_t *IDm);
    HRESULT (*nfc_get_felica_pmm)(uint8_t unit_no, uint64_t *PMm);
    HRESULT (*nfc_get_fw_version)(uint8_t unit_no, uint8_t *version, size_t version_size);
    HRESULT (*nfc_get_hw_version)(uint8_t unit_no, char *version, size_t version_size);
    HRESULT (*nfc_reset)(uint8_t unit_no);
    HRESULT (*nfc_radio_on)(uint8_t unit_no);
    HRESULT (*nfc_radio_off)(uint8_t unit_no);
    HRESULT (*nfc_to_update_mode)(uint8_t unit_no);
    HRESULT (*nfc_send_hex_data)(uint8_t unit_no, const uint8_t *payload,
            size_t payload_size, uint8_t *status_out);
    void (*led_set_color)(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b);
    void (*vfd_set_text)(const uint8_t *text, size_t text_len,
            const struct aime_io_vfd_state *state);
    void (*vfd_set_state)(const struct aime_io_vfd_state *state);
};

static const wchar_t *aimeio_mux_default_paths[] = {
    L"chunicontroller.dll",
    L"nativepassthrough.dll",
#ifdef _WIN64
    L"aimeio.dll",
#endif
};

static struct aimeio_mux_dll aimeio_mux_dlls[AIMEIO_MUX_MAX_DLLS];
static wchar_t aimeio_mux_paths[AIMEIO_MUX_MAX_DLLS][MAX_PATH];
static size_t aimeio_mux_path_count;
static size_t aimeio_mux_loaded_count;
static size_t aimeio_mux_delegated_count;
static bool aimeio_mux_aime2x_proxy_used;
static INIT_ONCE aimeio_mux_init_once = INIT_ONCE_STATIC_INIT;

static bool aimeio_mux_is_self_path(const wchar_t *path)
{
    const wchar_t *name;

    if (path == NULL) {
        return false;
    }

    name = wcsrchr(path, L'\\');
    if (name == NULL) {
        name = wcsrchr(path, L'/');
    }
    name = name != NULL ? name + 1 : path;

    return _wcsicmp(name, L"aimeio-mux.dll") == 0 ||
            _wcsicmp(name, L"aimeio-mux32.dll") == 0;
}

static void aimeio_mux_config_load(void)
{
    const wchar_t *filename;
    wchar_t key[16];

    aimeio_mux_path_count = 0;
    filename = get_config_path();

    for (size_t i = 0; i < AIMEIO_MUX_MAX_DLLS; i++) {
        wchar_t path[MAX_PATH];

        swprintf(key, _countof(key), L"dll%u", (unsigned int) (i + 1));
        GetPrivateProfileStringW(
                L"aimeio-mux",
                key,
                L"",
                path,
                _countof(path),
                filename);

        if (path[0] == L'\0') {
            continue;
        }

        if (aimeio_mux_is_self_path(path)) {
            dprintf(
                    "aimeio-mux: ignored self reference in [aimeio-mux] %S=%S\n",
                    key,
                    path);
            continue;
        }

        wcsncpy_s(
                aimeio_mux_paths[aimeio_mux_path_count],
                _countof(aimeio_mux_paths[aimeio_mux_path_count]),
                path,
                _TRUNCATE);
        aimeio_mux_path_count++;
    }
}

static void aimeio_mux_bind_optional(struct aimeio_mux_dll *dll)
{
    dll->nfc_get_mifare_block = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_mifare_block");
    dll->nfc_get_felica_pmm = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_felica_pmm");
    dll->nfc_get_fw_version = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_fw_version");
    dll->nfc_get_hw_version = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_hw_version");
    dll->nfc_reset = (void *) GetProcAddress(dll->module, "aime_io_nfc_reset");
    dll->nfc_radio_on = (void *) GetProcAddress(dll->module, "aime_io_nfc_radio_on");
    dll->nfc_radio_off = (void *) GetProcAddress(dll->module, "aime_io_nfc_radio_off");
    dll->nfc_to_update_mode = (void *) GetProcAddress(dll->module, "aime_io_nfc_to_update_mode");
    dll->nfc_send_hex_data = (void *) GetProcAddress(dll->module, "aime_io_nfc_send_hex_data");
    dll->vfd_set_text = (void *) GetProcAddress(dll->module, "aime_io_vfd_set_text");
    dll->vfd_set_state = (void *) GetProcAddress(dll->module, "aime_io_vfd_set_state");
}

#ifdef _WIN64
static void aimeio_mux_replace_basename(
        wchar_t *dst,
        size_t dst_count,
        const wchar_t *path,
        const wchar_t *basename)
{
    const wchar_t *name;
    const wchar_t *slash;
    size_t dir_len;

    slash = wcsrchr(path, L'\\');

    if (slash == NULL) {
        slash = wcsrchr(path, L'/');
    }

    name = slash != NULL ? slash + 1 : path;
    dir_len = (size_t) (name - path);

    if (dir_len == 0) {
        wcsncpy_s(dst, dst_count, basename, _TRUNCATE);
        return;
    }

    wcsncpy_s(dst, dst_count, path, dir_len);
    wcsncat_s(dst, dst_count, basename, _TRUNCATE);
}

static HINSTANCE aimeio_mux_load_aime2x_proxy(const wchar_t *path)
{
    HINSTANCE module;
    void (*set_proxy_path)(const wchar_t *path);
    wchar_t proxy_path[MAX_PATH];

    if (aimeio_mux_aime2x_proxy_used) {
        dprintf(
                "aimeio-mux: cannot load %S through aime2x; "
                "only one 32-bit proxy DLL is supported\n",
                path);
        return NULL;
    }

    aimeio_mux_replace_basename(
            proxy_path,
            _countof(proxy_path),
            path,
            L"aimeio-mux32.dll");

    dprintf("aimeio-mux: Loading %S through aime2x\n", proxy_path);

    module = LoadLibraryW(L"aime2x.dll");

    if (module == NULL) {
        dprintf(
                "aimeio-mux: failed to load aime2x.dll for %S: %lx\n",
                path,
                HRESULT_FROM_WIN32(GetLastError()));
        return NULL;
    }

    set_proxy_path = (void *) GetProcAddress(module, "aime_io_set_proxy_path");

    if (set_proxy_path == NULL) {
        dprintf("aimeio-mux: aime2x.dll does not support proxy path override\n");
        FreeLibrary(module);
        return NULL;
    }

    set_proxy_path(proxy_path);
    aimeio_mux_aime2x_proxy_used = true;
    return module;
}
#endif

static HRESULT aimeio_mux_load_one(const wchar_t *path, struct aimeio_mux_dll *dll)
{
    uint16_t (*get_api_version)(void);
    DWORD error;

    memset(dll, 0, sizeof(*dll));

    if (aimeio_mux_is_self_path(path)) {
        return E_INVALIDARG;
    }

    dll->module = LoadLibraryW(path);
    if (dll->module == NULL) {
        error = GetLastError();

        if (error == ERROR_BAD_EXE_FORMAT) {
#ifdef _WIN64
            if (aimeio_mux_aime2x_proxy_used) {
                dprintf("aimeio-mux: Delegated %S to aimeio-mux32.dll\n", path);
                aimeio_mux_delegated_count++;
                return S_FALSE;
            }

            dll->module = aimeio_mux_load_aime2x_proxy(path);
            if (dll->module != NULL) {
                dll->bridge = true;
            }
#endif
        }

        if (dll->module == NULL) {
            HRESULT hr = HRESULT_FROM_WIN32(error);
            if (error == ERROR_MOD_NOT_FOUND) {
                dprintf("aimeio-mux: Skipping missing/unavailable DLL: %S\n", path);
            } else {
                dprintf("aimeio-mux: Skipping unavailable DLL (err=%lu, hr=%lx): %S\n",
                        (unsigned long) error, hr, path);
            }
            memset(dll, 0, sizeof(*dll));
            return hr;
        }
    }

    GetModuleFileNameW(dll->module, dll->path, _countof(dll->path));
    if (dll->path[0] == L'\0') {
        wcsncpy_s(dll->path, _countof(dll->path), path, _TRUNCATE);
    }

    get_api_version = (void *) GetProcAddress(dll->module, "aime_io_get_api_version");
    dll->api_version = get_api_version != NULL ? get_api_version() : 0x0100;

    dll->init = (void *) GetProcAddress(dll->module, "aime_io_init");
    dll->nfc_poll = (void *) GetProcAddress(dll->module, "aime_io_nfc_poll");
    dll->nfc_get_aime_id = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_aime_id");
    dll->nfc_get_felica_id = (void *) GetProcAddress(dll->module, "aime_io_nfc_get_felica_id");
    dll->led_set_color = (void *) GetProcAddress(dll->module, "aime_io_led_set_color");

    if (dll->api_version >= 0x0200 || dll->init == NULL || dll->nfc_poll == NULL ||
            dll->nfc_get_aime_id == NULL || dll->nfc_get_felica_id == NULL ||
            dll->led_set_color == NULL) {
        dprintf("aimeio-mux: %S is not a compatible aimeio DLL\n", path);
        if (dll->bridge) {
            aimeio_mux_aime2x_proxy_used = false;
        }
        FreeLibrary(dll->module);
        memset(dll, 0, sizeof(*dll));
        return E_FAIL;
    }

    aimeio_mux_bind_optional(dll);
    return S_OK;
}

static BOOL CALLBACK aimeio_mux_init_once_cb(
        PINIT_ONCE init_once,
        PVOID parameter,
        PVOID *context)
{
    size_t count;
    (void) init_once;
    (void) parameter;
    (void) context;

    aimeio_mux_config_load();

    count = aimeio_mux_path_count != 0
            ? aimeio_mux_path_count
            : _countof(aimeio_mux_default_paths);

    dprintf(
            "aimeio-mux: using %S DLL list (%u entries)\n",
            aimeio_mux_path_count != 0 ? L"custom [aimeio-mux]" : L"default",
            (unsigned int) count);

    for (size_t i = 0; i < count && aimeio_mux_loaded_count < AIMEIO_MUX_MAX_DLLS; i++) {
        const wchar_t *path = aimeio_mux_path_count != 0
                ? aimeio_mux_paths[i]
                : aimeio_mux_default_paths[i];
        struct aimeio_mux_dll *dll = &aimeio_mux_dlls[aimeio_mux_loaded_count];
        HRESULT load_hr;

        load_hr = aimeio_mux_load_one(path, dll);

        if (load_hr == S_FALSE) {
            continue;
        }

        if (FAILED(load_hr)) {
            continue;
        }

        if (FAILED(dll->init())) {
            dprintf("aimeio-mux: %S init failed\n", path);
            if (dll->bridge) {
                aimeio_mux_aime2x_proxy_used = false;
            }
            FreeLibrary(dll->module);
            memset(dll, 0, sizeof(*dll));
            continue;
        }

        if (dll->bridge) {
            dprintf("aimeio-mux: Loaded aimeio-mux32.dll successfully\n");
        } else {
            dprintf("aimeio-mux: Loaded %S successfully\n", path);
        }

        aimeio_mux_loaded_count++;
    }

    if (aimeio_mux_aime2x_proxy_used) {
        dprintf(
                "aimeio-mux: Total initialized %u/%u DLLs successfully (%u delegated)\n",
                (unsigned int) aimeio_mux_loaded_count,
                (unsigned int) count,
                (unsigned int) aimeio_mux_delegated_count);
    } else {
        dprintf("aimeio-mux: Total initialized %u/%u DLLs successfully\n",
                (unsigned int) aimeio_mux_loaded_count,
                (unsigned int) count);
    }

    return TRUE;
}

static void aimeio_mux_ensure_init(void)
{
    InitOnceExecuteOnce(&aimeio_mux_init_once, aimeio_mux_init_once_cb, NULL, NULL);
}

uint16_t aime_io_get_api_version(void)
{
    return 0x0111;
}

HRESULT aime_io_init(void)
{
    aimeio_mux_ensure_init();
    if (aimeio_mux_loaded_count == 0) {
        dprintf("aimeio-mux: No sub-DLLs loaded; continuing in no-op mode\n");
    }
    return S_OK;
}

HRESULT aime_io_nfc_poll(uint8_t unit_no)
{
    bool any_ok = false;

    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        HRESULT hr = aimeio_mux_dlls[i].nfc_poll(unit_no);

        if (SUCCEEDED(hr)) {
            any_ok = true;
        }
    }

    return any_ok ? S_OK : S_FALSE;
}

HRESULT aime_io_nfc_get_aime_id(uint8_t unit_no, uint8_t *luid, size_t luid_size)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_aime_id(unit_no, luid, luid_size) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_get_mifare_block(uint8_t unit_no, uint8_t *block, size_t block_size)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_mifare_block != NULL &&
                aimeio_mux_dlls[i].nfc_get_mifare_block(unit_no, block, block_size) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_get_felica_id(uint8_t unit_no, uint64_t *IDm)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_felica_id(unit_no, IDm) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_get_felica_pmm(uint8_t unit_no, uint64_t *PMm)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_felica_pmm != NULL &&
                aimeio_mux_dlls[i].nfc_get_felica_pmm(unit_no, PMm) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_get_fw_version(uint8_t unit_no, uint8_t *version, size_t version_size)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_fw_version != NULL &&
                aimeio_mux_dlls[i].nfc_get_fw_version(unit_no, version, version_size) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_get_hw_version(uint8_t unit_no, char *version, size_t version_size)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_get_hw_version != NULL &&
                aimeio_mux_dlls[i].nfc_get_hw_version(unit_no, version, version_size) == S_OK) {
            return S_OK;
        }
    }

    return S_FALSE;
}

HRESULT aime_io_nfc_reset(uint8_t unit_no)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_reset != NULL) {
            aimeio_mux_dlls[i].nfc_reset(unit_no);
        }
    }

    return S_OK;
}

HRESULT aime_io_nfc_radio_on(uint8_t unit_no)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_radio_on != NULL) {
            aimeio_mux_dlls[i].nfc_radio_on(unit_no);
        }
    }

    return S_OK;
}

HRESULT aime_io_nfc_radio_off(uint8_t unit_no)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_radio_off != NULL) {
            aimeio_mux_dlls[i].nfc_radio_off(unit_no);
        }
    }

    return S_OK;
}

HRESULT aime_io_nfc_to_update_mode(uint8_t unit_no)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_to_update_mode != NULL) {
            aimeio_mux_dlls[i].nfc_to_update_mode(unit_no);
        }
    }

    return S_OK;
}

HRESULT aime_io_nfc_send_hex_data(
        uint8_t unit_no,
        const uint8_t *payload,
        size_t payload_size,
        uint8_t *status_out)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].nfc_send_hex_data != NULL &&
                aimeio_mux_dlls[i].nfc_send_hex_data(unit_no, payload, payload_size, status_out) == S_OK) {
            return S_OK;
        }
    }

    if (status_out != NULL) {
        *status_out = 0;
    }

    return S_FALSE;
}

void aime_io_led_set_color(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        aimeio_mux_dlls[i].led_set_color(unit_no, r, g, b);
    }
}

void aime_io_vfd_set_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].vfd_set_text != NULL) {
            aimeio_mux_dlls[i].vfd_set_text(text, text_len, state);
        }
    }
}

void aime_io_vfd_set_state(const struct aime_io_vfd_state *state)
{
    aimeio_mux_ensure_init();

    for (size_t i = 0; i < aimeio_mux_loaded_count; i++) {
        if (aimeio_mux_dlls[i].vfd_set_state != NULL) {
            aimeio_mux_dlls[i].vfd_set_state(state);
        }
    }
}
