#include <windows.h>
#include <shlwapi.h>

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "hooklib/path.h"
#include "hooklib/reg.h"

#include "platform/vfs.h"
#include "platform/sysfile.h"

#include "util/dprintf.h"

static void vfs_fixup_path(wchar_t *path, size_t max_count);
static HRESULT vfs_mkdir_rec(const wchar_t *path);
static HRESULT vfs_path_hook(const wchar_t *src, wchar_t *dest, size_t *count);
static HRESULT vfs_path_hook_nthome(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count);
static HRESULT vfs_path_hook_nthome_modern(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count);
static HRESULT vfs_path_hook_option(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count);
static HRESULT vfs_custom_path_hook(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count);
static HRESULT vfs_reg_read_amfs(void *bytes, uint32_t *nbytes);
static HRESULT vfs_reg_read_appdata(void *bytes, uint32_t *nbytes);
static HRESULT vfs_patch_sysfile(struct vfs_config *config);

static wchar_t vfs_nthome_real[MAX_PATH];
static wchar_t vfs_exe_dir[MAX_PATH];
static const wchar_t vfs_nthome[] = L"C:\\Documents and Settings\\AppUser";
static const size_t vfs_nthome_len = _countof(vfs_nthome) - 1;

static const wchar_t vfs_nthome_modern[] = L"C:\\Users\\AppUser";
static const size_t vfs_nthome_modern_len = _countof(vfs_nthome_modern) - 1;

static const wchar_t vfs_option[] = L"C:\\Mount\\Option";
static const size_t vfs_option_len = _countof(vfs_option) - 1;

static const wchar_t vfs_amfs[] = L"D:\\amfs\\";
static const size_t vfs_amfs_len = _countof(vfs_amfs) - 1;

static wchar_t vfs_appdata[MAX_PATH];
static size_t vfs_appdata_len;

static wchar_t hook_game_id[5] = {0};

static const struct reg_hook_val vfs_reg_vals[] = {
    {
        .name   = L"AMFS",
        .read   = vfs_reg_read_amfs,
        .type   = REG_SZ,
    }, {
        .name   = L"APPDATA",
        .read   = vfs_reg_read_appdata,
        .type   = REG_SZ
    },
};

static struct vfs_config vfs_config;

static HRESULT get_appdata_hook_path() {
    // At most cases, the hardcoded path is Y:\game_id
    int ret = swprintf(vfs_appdata, MAX_PATH, L"Y:\\%ls\\", hook_game_id);
    if (ret < 0) {
        return E_FAIL;
    }
    vfs_appdata_len = wcslen(vfs_appdata);
    return S_OK;
}

HRESULT vfs_hook_init(const struct vfs_config *config, const char* game_id, const char* keychip_game_id)
{
    wchar_t temp[MAX_PATH];
    size_t nthome_len;
    DWORD home_ok;
    HRESULT hr;

    assert(config != NULL);

    if (!config->enable) {
        return S_FALSE;
    }

    if (config->amfs[0] == L'\0') {
        dprintf("Vfs: FATAL: AMFS path not specified in INI file\n");

        return E_FAIL;
    }

    if (config->appdata[0] == L'\0') {
        dprintf("Vfs: FATAL: APPDATA path not specified in INI file\n");

        return E_FAIL;
    }

    if (config->option[0] == L'\0') {
        dprintf("Vfs: WARNING: OPTION path not specified in INI file\n");
    }

    // By default, we use the hardcoded game id in the hook, but if a keychip game id is provided, we use that instead
    if (game_id && game_id[0] != '\0') {
        mbstowcs(hook_game_id, game_id, 4);
    }
    
    if (keychip_game_id && keychip_game_id[0] != '\0') {
        mbstowcs(hook_game_id, keychip_game_id, 4);
    }

    // In theory, we should never get here without a game id
    if (hook_game_id[0] == L'\0') {
        dprintf("Vfs: FATAL: No game id specified\n");
        return E_FAIL;
    }

    // Construct the appdata path from the game id and the Y: drive
    hr = get_appdata_hook_path();
    if (FAILED(hr)) {
        dprintf("Vfs: FATAL: Failed to construct APPDATA path from game id\n");
        return hr;
    }

    home_ok = GetEnvironmentVariableW(
            L"USERPROFILE",
            vfs_nthome_real,
            _countof(vfs_nthome_real));

    if (!home_ok) {
        hr = HRESULT_FROM_WIN32(GetLastError());
        dprintf("Vfs: Failed to query %%USERPROFILE%% env var: %x\n",
                (int) hr);

        return hr;
    }

    memcpy(&vfs_config, config, sizeof(*config));

    vfs_fixup_path(vfs_nthome_real, _countof(vfs_nthome_real));
    vfs_fixup_path(vfs_config.amfs, _countof(vfs_config.amfs));
    vfs_fixup_path(vfs_config.appdata, _countof(vfs_config.appdata));

    vfs_exe_dir[0] = L'\0';
    if (GetModuleFileNameW(NULL, vfs_exe_dir, _countof(vfs_exe_dir)) > 0) {
        wchar_t *slash = wcsrchr(vfs_exe_dir, L'\\');
        wchar_t *fslash = wcsrchr(vfs_exe_dir, L'/');
        if (fslash != NULL && (slash == NULL || fslash > slash)) {
            slash = fslash;
        }
        if (slash != NULL) {
            slash[1] = L'\0';
        } else {
            vfs_exe_dir[0] = L'\0';
        }
    }

    if (vfs_config.option[0] != L'\0') {
        vfs_fixup_path(vfs_config.option, _countof(vfs_config.option));
    }

    hr = vfs_mkdir_rec(vfs_config.amfs);

    if (FAILED(hr)) {
        dprintf("Vfs: Failed to create AMFS dir %S: %x\n",
                config->amfs,
                (int) hr);
    }

    vfs_patch_sysfile(&vfs_config);

    hr = vfs_mkdir_rec(vfs_config.appdata);

    if (FAILED(hr)) {
        dprintf("Vfs: Failed to create APPDATA dir %S: %x\n",
                config->appdata,
                (int) hr);

        dprintf("Vfs: NOTE: SEGA Y: drive APPDATA, not Windows %%APPDATA%%.\n");
    }

    /* Need to create the temp subdirectory, not just nthome itself */

    nthome_len = wcslen(vfs_nthome_real);
    wcscpy_s(temp, _countof(temp), vfs_nthome_real);
    wcscpy_s(temp + nthome_len, _countof(temp) - nthome_len, L"temp");

    hr = vfs_mkdir_rec(temp);

    if (FAILED(hr)) {
        dprintf("Vfs: Failed to create %S: %x\n", temp, (int) hr);
    }

    /* Not auto-creating option directory as it is normally a read-only mount */

    hr = path_hook_push(vfs_path_hook);

    if (FAILED(hr)) {
        return hr;
    }

    hr = path_hook_push(vfs_path_hook_nthome);

    if (FAILED(hr)) {
        return hr;
    }

    hr = path_hook_push(vfs_path_hook_nthome_modern);

    if (FAILED(hr)) {
        return hr;
    }

    if (vfs_config.option[0] != L'\0') {
        hr = path_hook_push(vfs_path_hook_option);

        if (FAILED(hr)) {
            return hr;
        }
    }

    hr = path_hook_push(vfs_custom_path_hook);

    if (FAILED(hr)) {
        return hr;
    }

    hr = reg_hook_push_key(
            HKEY_LOCAL_MACHINE,
            L"SYSTEM\\SEGA\\SystemProperty\\mount",
            vfs_reg_vals,
            _countof(vfs_reg_vals));

    if (FAILED(hr)) {
        return hr;
    }

    return S_OK;
}

static void vfs_fixup_path(wchar_t *path, size_t max_count)
{
    size_t count;
    wchar_t abspath[MAX_PATH];

    assert(path != NULL);
    /* Requirement for PathIsRelativeW */
    assert(max_count <= MAX_PATH);

    if (PathIsRelativeW(path)) {
        count = GetFullPathNameW(path, _countof(abspath), abspath, NULL);

        /* GetFullPathName's length return value is tricky, because it includes
           the NUL terminator on failure, but doesn't on success.
           Check if it fits the temp buf (else it's a failure and includes NUL
           anyway), then if it fits the target buf, NUL included. */
        if (count == 0 || count > _countof(abspath) || count >= max_count) {
            goto fail;
        }

        wcscpy_s(path, max_count, abspath);
    } else {
        count = wcslen(path);
    }

    if (path_is_separator_w(path[count - 1])) {
        return;
    }

    if (count + 2 > max_count) {
        goto fail;
    }

    path[count + 0] = L'\\';
    path[count + 1] = L'\0';
    return;

fail:
    dprintf("Vfs: FATAL: Path too long: %S\n", path);
    abort();
}

static HRESULT vfs_mkdir_rec(const wchar_t *path)
{
    wchar_t *copy;
    wchar_t *pos;
    wchar_t wc;
    HRESULT hr;
    DWORD attr;
    BOOL ok;

    assert(path != NULL);

    copy = _wcsdup(path);

    if (copy == NULL) {
        hr = HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);

        goto end;
    }

    pos = copy;

    do {
        wc = *pos;

        if (wc == L'\0' || wc == L'/' || wc == L'\\') {
            *pos = L'\0';
            attr = GetFileAttributesW(copy);

            if (attr == INVALID_FILE_ATTRIBUTES) {
                ok = CreateDirectoryW(copy, NULL);

                if (!ok) {
                    hr = HRESULT_FROM_WIN32(GetLastError());

                    goto end;
                }
            }

            *pos = wc;
        }

        pos++;
    } while (wc != L'\0');

    hr = S_OK;

end:
    free(copy);

    return hr;
}

static HRESULT vfs_patch_sysfile(struct vfs_config *config) {
    char sysfilename[1024];
    size_t len;
    int ret;
    sysfile_image_t nvram;

    wcstombs_s(&len, sysfilename, 1024, config->amfs, 1000);
    strcpy_s(sysfilename+len-1, 24, "sysfile.dat");

    ret = sysfile_image_load(sysfilename, &nvram);
    if (ret) {
        if (ret == ENOENT) {
            // Create empty nvram
            memset(&nvram, 0, sizeof(nvram));
            dprintf("VFS amfs/sysfile.dat: Creating blank NVRAM image\n");
        } else {
            dprintf("VFS amfs/sysfile.dat: Cannot read NVRAM: %s\n", strerror(ret));
            return S_FALSE;
        }
    }

    // NVRAM backup is not understood. Don't enable backup logic unless you can
    // confirm its behavior
    /*
    if (sysfile_block_ensure_integrity(&nvram, 20) != 0) {
        dprintf("VFS amfs/sysfile.dat: Warning: NVRAM has non-recoverable errors. "
                "Delete sysfile.dat if you encounter problems\n");
    }
    */

    nvram.block[20].data[8] = config->dipsw;
    nvram.block[20].crc = sysfile_block_crc(&nvram.block[20]);
    // nvram.backup[20].data[8] = config->dipsw;
    // nvram.backup[20].crc = sysfile_block_crc(&nvram.backup[20]);

    ret = sysfile_image_save(sysfilename, &nvram);
    if (ret) {
        dprintf("VFS amfs/sysfile.dat: Cannot write NVRAM: %s\n", strerror(ret));
        return S_FALSE;
    }

    return S_OK;
}

static bool vfs_path_has_dir_prefix(const wchar_t *path, const wchar_t *dir)
{
    size_t dir_len;

    if (path == NULL || dir == NULL || dir[0] == L'\0') {
        return false;
    }

    dir_len = wcslen(dir);
    if (path_compare_w(path, dir, dir_len) == 0) {
        return true;
    }

    /* Also match without trailing separator (e.g. directory existence checks) */
    if (dir_len > 1 && path_is_separator_w(dir[dir_len - 1])) {
        size_t trimmed_len = dir_len - 1;
        if (path_compare_w(path, dir, trimmed_len) == 0 &&
                (path[trimmed_len] == L'\0' || path_is_separator_w(path[trimmed_len]))) {
            return true;
        }
    }

    return false;
}

static bool vfs_should_skip_drive_redirect(const wchar_t *src)
{
    /*
     * When the game executable or configured VFS target directories live on
     * the same drive letter as virtual AMFS (E:) or APPDATA (Y:), do not
     * redirect paths that already belong to the executable directory or the
     * resolved VFS target directories (e.g. E:\Games\...\Sinmai_Data).
     */
    if ((wcslen(vfs_exe_dir) > 3 && vfs_path_has_dir_prefix(src, vfs_exe_dir)) ||
            vfs_path_has_dir_prefix(src, vfs_config.amfs) ||
            vfs_path_has_dir_prefix(src, vfs_config.appdata) ||
            vfs_path_has_dir_prefix(src, vfs_config.option)) {
        return true;
    }

    return false;
}

static HRESULT vfs_path_hook(const wchar_t *src, wchar_t *dest, size_t *count)
{
    const wchar_t *redir;
    size_t required;
    size_t redir_len;
    size_t shift;
    size_t src_len;

    assert(src != NULL);
    assert(count != NULL);

    if (src[0] == L'\0' || src[1] != L':') {
        return S_FALSE;
    }

    if (vfs_config.is_alls)
    {
        if (path_compare_w(src, vfs_amfs, vfs_amfs_len) == 0) {
            shift = path_is_separator_w(src[vfs_amfs_len]) ? 1 : 0;
            redir = vfs_config.amfs;
            redir_len = wcslen(redir);
            src_len = vfs_amfs_len;
            required = wcslen(src) - vfs_amfs_len - shift + redir_len + 1;
        }
        // Sometimes the game uses the appdata path provided appended with the game id, we also need to redirect that
        else if (wcsncmp(src, vfs_appdata, vfs_appdata_len) == 0 && wcsstr(src + vfs_appdata_len, hook_game_id) == src + vfs_appdata_len) {
            shift = path_is_separator_w(src[vfs_appdata_len + wcslen(hook_game_id)]) ? 1 : 0;
            redir = vfs_config.appdata;
            redir_len = wcslen(redir);
            src_len = vfs_appdata_len + wcslen(hook_game_id);
            required = wcslen(src) - src_len - shift + redir_len + 1;
        }
        // This one is the normal appdata path returned to the game
        else if (path_compare_w(src, vfs_appdata, vfs_appdata_len) == 0) {
            shift = path_is_separator_w(src[vfs_appdata_len]) ? 1 : 0;
            redir = vfs_config.appdata;
            redir_len = wcslen(redir);
            src_len = vfs_appdata_len;
            required = wcslen(src) - vfs_appdata_len - shift + redir_len + 1;
        }
        else
        {
            return S_FALSE;
        }
    }
    else
    {
        if (vfs_should_skip_drive_redirect(src)) {
            return S_FALSE;
        }

        switch (src[0]) {
            case L'e':
            case L'E':
                redir = vfs_config.amfs;

                break;

            case L'y':
            case L'Y':
                redir = vfs_config.appdata;

                break;

            default:
                return S_FALSE;
        }

        shift = path_is_separator_w(src[2]) ? 1 : 0;
        src_len = 2;

        /* Cut off <prefix>\, replace with redir path, count NUL terminator */

        redir_len = wcslen(redir);
        required = wcslen(src) - src_len - shift + redir_len + 1;
    }

    if (dest != NULL) {
        if (required > *count) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        wcscpy_s(dest, *count, redir);
        wcscpy_s(dest + redir_len, *count - redir_len, src + src_len + shift);
    }

    *count = required;

    return S_OK;
}

static HRESULT vfs_path_hook_nthome(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count)
{
    size_t required;
    size_t redir_len;
    size_t shift;

    assert(src != NULL);
    assert(count != NULL);

    /* Case-insensitive check to see if src starts with vfs_nthome */

    if (path_compare_w(src, vfs_nthome, vfs_nthome_len) != 0) {
        return S_FALSE;
    }

    /* Check if the character after vfs_nthome is a separator or the end of
       the string */

    if (!path_is_separator_w(src[vfs_nthome_len]) &&
            src[vfs_nthome_len] != L'\0')
    {
        return S_FALSE;
    }

    /* Cut off the matched <prefix>\, add the replaced prefix, count NUL */

    shift = path_is_separator_w(src[vfs_nthome_len]) ? 1 : 0;
    redir_len = wcslen(vfs_nthome_real);
    required = wcslen(src) - vfs_nthome_len - shift + redir_len + 1;

    if (dest != NULL) {
        if (required > *count) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        wcscpy_s(dest, *count, vfs_nthome_real);
        wcscpy_s(dest + redir_len, *count - redir_len, src + vfs_nthome_len + shift);
    }

    *count = required;

    return S_OK;
}

static HRESULT vfs_path_hook_nthome_modern(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count)
{
    size_t required;
    size_t redir_len;
    size_t shift;

    assert(src != NULL);
    assert(count != NULL);

    /* Case-insensitive check to see if src starts with vfs_nthome_modern */

    if (path_compare_w(src, vfs_nthome_modern, vfs_nthome_modern_len) != 0) {
        return S_FALSE;
    }

    /* Check if the character after vfs_nthome_modern is a separator or the end of
       the string */

    if (!path_is_separator_w(src[vfs_nthome_modern_len]) &&
            src[vfs_nthome_modern_len] != L'\0')
    {
        return S_FALSE;
    }

    /* Cut off the matched <prefix>\, add the replaced prefix, count NUL */

    shift = path_is_separator_w(src[vfs_nthome_modern_len]) ? 1 : 0;
    redir_len = wcslen(vfs_nthome_real);
    required = wcslen(src) - vfs_nthome_modern_len - shift + redir_len + 1;

    if (dest != NULL) {
        if (required > *count) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        wcscpy_s(dest, *count, vfs_nthome_real);
        wcscpy_s(dest + redir_len, *count - redir_len, src + vfs_nthome_modern_len + shift);
    }

    *count = required;

    return S_OK;
}

static HRESULT vfs_path_hook_option(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count)
{
    size_t required;
    size_t redir_len;
    size_t shift;

    assert(src != NULL);
    assert(count != NULL);

    /* Case-insensitive check to see if src starts with vfs_option */

    if (path_compare_w(src, vfs_option, vfs_option_len) != 0) {
        return S_FALSE;
    }

    /* Check if the character after vfs_nthome is a separator or the end of
       the string */

    if (!path_is_separator_w(src[vfs_option_len]) &&
            src[vfs_option_len] != L'\0')
    {
        return S_FALSE;
    }

    /* Cut off the matched <prefix>\, add the replaced prefix, count NUL */

    shift = path_is_separator_w(src[vfs_option_len]) ? 1 : 0;
    redir_len = wcslen(vfs_config.option);
    required = wcslen(src) - vfs_option_len - shift + redir_len + 1;

    if (dest != NULL) {
        if (required > *count) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        wcscpy_s(dest, *count, vfs_config.option);
        wcscpy_s(dest + redir_len, *count - redir_len, src + vfs_option_len + shift);
    }

    *count = required;

    return S_OK;
}

static HRESULT vfs_custom_path_hook(
        const wchar_t *src,
        wchar_t *dest,
        size_t *count)
{
    assert(src != NULL);
    assert(count != NULL);

    for (size_t i = 0; i < VFS_MAX_REDIRECTIONS; i++) {
        const wchar_t *from = vfs_config.redirections[i].from;
        const wchar_t *to = vfs_config.redirections[i].to;
        size_t from_len;
        size_t to_len;
        size_t required;

        if (from[0] == L'\0' || to[0] == L'\0') {
            continue;
        }

        from_len = wcslen(from);
        if (path_compare_w(src, from, from_len) != 0) {
            continue;
        }

        /* Enforce path boundary so \\.\COM1 does not falsely match \\.\COM10,
           while still allowing redirectionNfrom with a trailing separator. */
        if (src[from_len] != L'\0' &&
                !path_is_separator_w(src[from_len]) &&
                !(from_len > 0 && path_is_separator_w(from[from_len - 1]))) {
            continue;
        }

        to_len = wcslen(to);
        required = wcslen(src) - from_len + to_len + 1;

        if (dest != NULL) {
            if (required > *count) {
                return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            }

            wcscpy_s(dest, *count, to);
            wcscpy_s(dest + to_len, *count - to_len, src + from_len);
        }

        *count = required;
        return S_OK;
    }

    return S_FALSE;
}

static HRESULT vfs_reg_read_amfs(void *bytes, uint32_t *nbytes)
{
    return reg_hook_read_wstr(bytes, nbytes, vfs_amfs);
}

static HRESULT vfs_reg_read_appdata(void *bytes, uint32_t *nbytes)
{
    return reg_hook_read_wstr(bytes, nbytes, vfs_appdata);
}
