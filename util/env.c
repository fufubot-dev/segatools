#include "util/env.h"
#include "util/dprintf.h"
#include "util/lib.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static bool path_exists(const wchar_t *path);
static bool path_or_example_exists(const wchar_t *path);
static void resolve_config_path(
        wchar_t *out,
        size_t count,
        const wchar_t *input);
static void resolve_config_path_from_module_dir(
        wchar_t *out,
        size_t count,
        const wchar_t *input);
static void resolve_config_path_with_fallback(
        wchar_t *out,
        size_t count,
        const wchar_t *input,
        bool *used_module_dir);
static void build_sibling_path(
        wchar_t *out,
        size_t count,
        const wchar_t *base_path,
        const wchar_t *name);
const wchar_t *get_config_path(void)
{
    static wchar_t path[MAX_PATH];
    static LONG initialized;

    if (InterlockedCompareExchange(&initialized, 2, 2) != 2) {
        LONG state;

        state = InterlockedCompareExchange(&initialized, 1, 0);

        if (state == 0) {
            bool used_module_dir;
            wchar_t resolved[MAX_PATH];
            wchar_t env_path[MAX_PATH];

            used_module_dir = false;
            resolved[0] = L'\0';
            env_path[0] = L'\0';

            if (!GetEnvironmentVariableW(
                    L"SEGATOOLS_CONFIG_PATH",
                    env_path,
                    _countof(env_path))
                    || env_path[0] == L'\0') {
                resolve_config_path_with_fallback(
                        resolved,
                        _countof(resolved),
                        L".\\segatools.ini",
                        &used_module_dir);
            } else {
                resolve_config_path_with_fallback(
                        resolved,
                        _countof(resolved),
                        env_path,
                        &used_module_dir);
            }

            wcscpy_s(path, _countof(path), resolved);

            dprintf(
                    "Config: Using %S%s\n",
                    path,
                    used_module_dir ? " (module-dir fallback)" : "");
            SetEnvironmentVariableW(L"SEGATOOLS_CONFIG_PATH", path);
            InterlockedExchange(&initialized, 2);
        } else {
            while (InterlockedCompareExchange(&initialized, 2, 2) != 2) {
                Sleep(1);
            }
        }
    }

    return path;
}

static void resolve_config_path(
        wchar_t *out,
        size_t count,
        const wchar_t *input)
{
    DWORD result;
    wchar_t resolved[MAX_PATH];

    if (out == NULL || count == 0) {
        return;
    }

    out[0] = L'\0';

    if (input == NULL || input[0] == L'\0') {
        return;
    }

    result = GetFullPathNameW(input, _countof(resolved), resolved, NULL);

    if (result == 0 || result >= _countof(resolved) || result >= count) {
        wcscpy_s(out, count, input);
        return;
    }

    wcscpy_s(out, count, resolved);
}

static bool path_exists(const wchar_t *path)
{
    DWORD attrs;

    attrs = GetFileAttributesW(path);

    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool path_or_example_exists(const wchar_t *path)
{
    wchar_t example_path[MAX_PATH];

    if (path_exists(path)) {
        return true;
    }

    build_sibling_path(
            example_path,
            _countof(example_path),
            path,
            L"segatools.example.ini");

    return path_exists(example_path);
}

static void resolve_config_path_from_module_dir(
        wchar_t *out,
        size_t count,
        const wchar_t *input)
{
    wchar_t *module_path;
    const wchar_t *slash;
    size_t prefix_len;

    if (out == NULL || count == 0) {
        return;
    }

    out[0] = L'\0';

    if (input == NULL || input[0] == L'\0') {
        return;
    }

    module_path = module_file_name(NULL);

    if (module_path == NULL || module_path[0] == L'\0') {
        free(module_path);
        return;
    }

    slash = wcsrchr(module_path, L'\\');

    if (slash == NULL) {
        slash = wcsrchr(module_path, L'/');
    }

    if (slash == NULL) {
        free(module_path);
        return;
    }

    prefix_len = (size_t) (slash - module_path + 1);

    if (prefix_len >= count) {
        prefix_len = count - 1;
    }

    wcsncpy_s(out, count, module_path, prefix_len);
    wcscat_s(out, count, input);
    free(module_path);
    resolve_config_path(out, count, out);
}

static void resolve_config_path_with_fallback(
        wchar_t *out,
        size_t count,
        const wchar_t *input,
        bool *used_module_dir)
{
    wchar_t module_path[MAX_PATH];

    if (used_module_dir != NULL) {
        *used_module_dir = false;
    }

    resolve_config_path(out, count, input);

    if (out[0] != L'\0' && path_or_example_exists(out)) {
        return;
    }

    resolve_config_path_from_module_dir(module_path, _countof(module_path), input);

    if (module_path[0] == L'\0' || !path_or_example_exists(module_path)) {
        return;
    }

    wcscpy_s(out, count, module_path);

    if (used_module_dir != NULL) {
        *used_module_dir = true;
    }
}

static void build_sibling_path(
        wchar_t *out,
        size_t count,
        const wchar_t *base_path,
        const wchar_t *name)
{
    const wchar_t *slash;
    size_t prefix_len;

    if (out == NULL || count == 0) {
        return;
    }

    out[0] = L'\0';

    if (base_path == NULL || name == NULL) {
        return;
    }

    slash = wcsrchr(base_path, L'\\');

    if (slash == NULL) {
        slash = wcsrchr(base_path, L'/');
    }

    if (slash == NULL) {
        wcscpy_s(out, count, name);
        return;
    }

    prefix_len = (size_t) (slash - base_path + 1);

    if (prefix_len >= count) {
        prefix_len = count - 1;
    }

    wcsncpy_s(out, count, base_path, prefix_len);
    wcscat_s(out, count, name);
}
