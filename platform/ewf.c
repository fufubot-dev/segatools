#include <windows.h>
#include <shlwapi.h>

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "hook/iohook.h"
#include "hook/table.h"

#include "platform/ewf.h"

#include "util/dprintf.h"

static const struct ewf_config *ewf_config;
static struct ewf_virtual_file virtual_file_table[EWF_MAX_VIRTUAL_FILES];
static struct ewf_real_handle *handle_table;
static uint32_t handle_table_size;
static CRITICAL_SECTION file_table_lock;
static CRITICAL_SECTION handle_table_lock;
static wchar_t windows_directory[MAX_PATH];

static const wchar_t *default_drive = L"C:\\";
static const wchar_t default_paths[][MAX_PATH] = {
    L"alib.conf",
    L"cacert.pem",
    L"first_ar.conf",
    L"last_pras.log",
    L"last_shime.log",
    L"play_history.csv",
};

static HRESULT atow(const char *string, wchar_t **result);
static BOOL ewf_needs_virtualization(const wchar_t *path);
static struct ewf_virtual_file *ewf_get_virtual_file(HANDLE handle);
static struct ewf_virtual_file *ewf_find_virtual_file(const wchar_t *path);
static struct ewf_virtual_file *ewf_create_virtual_file(const wchar_t *path);
static struct ewf_real_handle *ewf_open_virtual_file(HANDLE virtual_handle);
static struct ewf_real_handle *ewf_get_real_handle(HANDLE real_handle);
static BOOL ewf_close_virtual_file(HANDLE real_handle);
static HRESULT ewf_handle_irp(struct irp *irp);
static HRESULT ewf_handle_open(struct irp *irp);
static HRESULT ewf_handle_close(const struct irp *irp, const struct ewf_real_handle *file);
static HRESULT ewf_handle_read(struct irp *irp, struct ewf_real_handle *handle);
static HRESULT ewf_handle_write(const struct irp *irp, struct ewf_real_handle *handle);
static int __cdecl hook_stat64i32(const char *path, struct _stat64i32 *buffer);
static int (__cdecl *next_stat64i32)(const char *path, struct _stat64i32 *buffer);

static const struct hook_symbol ewf_hook_syms[] = {
    {
        .name = "__imp__stat64i32",
        .patch = hook_stat64i32,
        .link = (void **) &next_stat64i32,
    },
    {
        .name = "_stat64i32",
        .patch = hook_stat64i32,
        .link = (void **) &next_stat64i32,
    },
};

static HRESULT atow(const char *string, wchar_t **result)
{
    size_t n;
    wchar_t *widestring;

    if (string == NULL) {
        *result = NULL;
        return S_FALSE;
    }

    n = strlen(string);
    widestring = malloc((n + 1) * sizeof(wchar_t));

    if (widestring == NULL) {
        return E_OUTOFMEMORY;
    }

    mbstowcs_s(NULL, widestring, n + 1, string, n);
    *result = widestring;

    return S_OK;
}

static BOOL ewf_needs_virtualization(const wchar_t *path)
{
    size_t i;

    if (path == NULL) {
        return FALSE;
    }

    if (ewf_config->full) {
        if (PathIsPrefixW(default_drive, path) && !PathIsPrefixW(windows_directory, path)) {
            return TRUE;
        }
    } else {
        for (i = 0; i < _countof(default_paths); i++) {
            if (PathMatchSpecW(path, default_paths[i])) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

static struct ewf_virtual_file *ewf_get_virtual_file(HANDLE handle)
{
    struct ewf_virtual_file *ret;
    int i;

    ret = NULL;

    EnterCriticalSection(&file_table_lock);

    for (i = 0; i < EWF_MAX_VIRTUAL_FILES; i++) {
        if (virtual_file_table[i].virtual_handle == handle) {
            ret = &virtual_file_table[i];
            break;
        }
    }

    LeaveCriticalSection(&file_table_lock);

    return ret;
}

static struct ewf_virtual_file *ewf_find_virtual_file(const wchar_t *path)
{
    struct ewf_virtual_file *ret;
    int i;

    if (path == NULL) {
        return NULL;
    }

    ret = NULL;

    EnterCriticalSection(&file_table_lock);

    for (i = 0; i < EWF_MAX_VIRTUAL_FILES; i++) {
        if (virtual_file_table[i].virtual_handle != NULL
                && wcscmp(virtual_file_table[i].path, path) == 0) {
            ret = &virtual_file_table[i];
            break;
        }
    }

    LeaveCriticalSection(&file_table_lock);

    return ret;
}

static struct ewf_virtual_file *ewf_create_virtual_file(const wchar_t *path)
{
    struct ewf_virtual_file *ret;
    HRESULT hr;
    int i;

    assert(path != NULL);

    ret = NULL;

    EnterCriticalSection(&file_table_lock);

    for (i = 0; i < EWF_MAX_VIRTUAL_FILES; i++) {
        if (virtual_file_table[i].virtual_handle == NULL) {
            hr = iohook_open_nul_fd(&virtual_file_table[i].virtual_handle);

            if (FAILED(hr)) {
                dprintf("EWF: Could not create handle: Failed to get NUL handle: %lx\n", hr);
                break;
            }

            dprintf("EWF: Created virtual file: %ls\n", path);
            wcscpy_s(virtual_file_table[i].path, _countof(virtual_file_table[i].path), path);
            virtual_file_table[i].length = 0;
            virtual_file_table[i].alloc_length = 0;
            virtual_file_table[i].data = NULL;
            ret = &virtual_file_table[i];
            break;
        }
    }

    LeaveCriticalSection(&file_table_lock);

    if (ret == NULL) {
        dprintf("EWF: Could not create handle: Too many virtualized files\n");
    }

    return ret;
}

static struct ewf_real_handle *ewf_open_virtual_file(HANDLE virtual_handle)
{
    struct ewf_virtual_file *file;
    struct ewf_real_handle *ret;
    HRESULT hr;
    int i;

    file = ewf_get_virtual_file(virtual_handle);

    if (file == NULL) {
        dprintf("EWF: open failed: invalid handle\n");
        return NULL;
    }

    ret = NULL;

    EnterCriticalSection(&handle_table_lock);

    for (i = 0; i < (int) handle_table_size; i++) {
        if (handle_table[i].real_handle == NULL) {
            hr = iohook_open_nul_fd(&handle_table[i].real_handle);

            if (FAILED(hr)) {
                dprintf("EWF: Could not create handle: Failed to get NUL handle: %lx\n", hr);
                break;
            }

            handle_table[i].virtual_file = file;
            handle_table[i].offset = 0;
            ret = &handle_table[i];
            break;
        }
    }

    LeaveCriticalSection(&handle_table_lock);

    if (ret == NULL) {
        dprintf("EWF: Could not create handle: Too many open files\n");
    }

    return ret;
}

static struct ewf_real_handle *ewf_get_real_handle(HANDLE real_handle)
{
    struct ewf_real_handle *match;
    int i;

    if (real_handle == NULL) {
        return NULL;
    }

    match = NULL;

    EnterCriticalSection(&handle_table_lock);

    for (i = 0; i < (int) handle_table_size; i++) {
        if (handle_table[i].real_handle == real_handle) {
            match = &handle_table[i];
            break;
        }
    }

    LeaveCriticalSection(&handle_table_lock);

    return match;
}

static BOOL ewf_close_virtual_file(HANDLE real_handle)
{
    struct ewf_real_handle *match;
    int i;

    match = NULL;

    EnterCriticalSection(&handle_table_lock);

    for (i = 0; i < (int) handle_table_size; i++) {
        if (handle_table[i].real_handle == real_handle) {
            match = &handle_table[i];
            handle_table[i].real_handle = NULL;
            handle_table[i].virtual_file = NULL;
            handle_table[i].offset = 0;
            break;
        }
    }

    LeaveCriticalSection(&handle_table_lock);

    if (match != NULL) {
        return CloseHandle(real_handle);
    }

    SetLastError(ERROR_INVALID_HANDLE);
    return FALSE;
}

void ewf_hook_insert_hooks(HMODULE target)
{
    hook_table_apply(target, "msvcr110d.dll", ewf_hook_syms, _countof(ewf_hook_syms));
    hook_table_apply(target, "msvcr110.dll", ewf_hook_syms, _countof(ewf_hook_syms));
}

HRESULT ewf_hook_init(const struct ewf_config *config)
{
    wchar_t executable_path[MAX_PATH];

    assert(config != NULL);

    ewf_config = config;

    if (!config->enable) {
        return S_FALSE;
    }

    handle_table_size = config->full ? 50000 : 1024;
    handle_table = calloc(handle_table_size, sizeof(*handle_table));

    if (handle_table == NULL) {
        return E_OUTOFMEMORY;
    }

    GetWindowsDirectoryW(windows_directory, _countof(windows_directory));

    if (config->full) {
        GetModuleFileNameW(NULL, executable_path, _countof(executable_path));

        if (PathIsPrefixW(default_drive, executable_path)) {
            dprintf("FATAL: EWF full virtualization cannot be enabled with the game executable being located on %ls\n", default_drive);
            return E_FAIL;
        }
    }

    dprintf(
            "EWF: Virtualizing disk I/O to %s\n",
            config->full ? "the entirety of the C:\\ drive" : "the ALPB billing directory");

    InitializeCriticalSection(&handle_table_lock);
    InitializeCriticalSection(&file_table_lock);

    ewf_hook_insert_hooks(NULL);

    return iohook_push_handler(ewf_handle_irp);
}

static HRESULT ewf_handle_irp(struct irp *irp)
{
    struct ewf_real_handle *h;

    assert(irp != NULL);

    h = NULL;

    if (irp->op == IRP_OP_OPEN) {
        if (!ewf_needs_virtualization(irp->open_filename)) {
            return iohook_invoke_next(irp);
        }
    } else {
        h = ewf_get_real_handle(irp->fd);

        if (h == NULL) {
            return iohook_invoke_next(irp);
        }
    }

    switch (irp->op) {
    case IRP_OP_OPEN:
        return ewf_handle_open(irp);

    case IRP_OP_WRITE:
        return ewf_handle_write(irp, h);

    case IRP_OP_READ:
        return ewf_handle_read(irp, h);

    case IRP_OP_CLOSE:
        return ewf_handle_close(irp, h);

    default:
        return HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION);
    }
}

static HRESULT ewf_handle_open(struct irp *irp)
{
    struct ewf_virtual_file *f;
    const struct ewf_real_handle *h;

    assert(irp != NULL);

    if (irp->ovl != NULL) {
        dprintf("EWF: async file operations not supported\n");
        return E_NOTIMPL;
    }

    f = ewf_find_virtual_file(irp->open_filename);

    switch (irp->open_creation) {
    case CREATE_NEW:
        if (f != NULL) {
            return HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
        }

        f = ewf_create_virtual_file(irp->open_filename);
        break;

    case CREATE_ALWAYS:
        if (f != NULL) {
            SetLastError(ERROR_ALREADY_EXISTS);
            f->length = 0;
            f->alloc_length = 0;
            free(f->data);
            f->data = NULL;
        } else {
            f = ewf_create_virtual_file(irp->open_filename);
        }
        break;

    case OPEN_EXISTING:
        if (f == NULL) {
            return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
        }
        break;

    case OPEN_ALWAYS:
        if (f != NULL) {
            SetLastError(ERROR_ALREADY_EXISTS);
        } else {
            f = ewf_create_virtual_file(irp->open_filename);
        }
        break;

    case TRUNCATE_EXISTING:
        if (f == NULL) {
            return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
        }

        f->length = 0;
        f->alloc_length = 0;
        free(f->data);
        f->data = NULL;
        break;

    default:
        return E_INVALIDARG;
    }

    if (f == NULL) {
        return E_FAIL;
    }

    h = ewf_open_virtual_file(f->virtual_handle);

    if (h == NULL) {
        return E_FAIL;
    }

    irp->fd = h->real_handle;
    return S_OK;
}

static HRESULT ewf_handle_close(const struct irp *irp, const struct ewf_real_handle *file)
{
    assert(irp != NULL);
    assert(file != NULL);

    return ewf_close_virtual_file(file->real_handle) ? S_OK : E_FAIL;
}

static HRESULT ewf_handle_read(struct irp *irp, struct ewf_real_handle *handle)
{
    const struct ewf_virtual_file *f;
    size_t pos;
    size_t to_read;
    size_t max;

    assert(irp != NULL);
    assert(handle != NULL);

    f = handle->virtual_file;
    pos = handle->offset;
    to_read = irp->read.nbytes;
    max = f->length;

    if (pos > max) {
        dprintf("EWF: Out-of-bounds read from %ls\n", f->path);
        return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
    }

    if (max == 0 || pos >= max || to_read == 0) {
        irp->read.pos = 0;
        return S_FALSE;
    }

    if (pos + to_read > max) {
        to_read = max - pos;
    }

    memcpy(irp->read.bytes, (const uint8_t *) f->data + pos, to_read);
    irp->read.pos = to_read;
    handle->offset += to_read;

    return S_OK;
}

static HRESULT ewf_handle_write(const struct irp *irp, struct ewf_real_handle *handle)
{
    struct ewf_virtual_file *f;
    const void *data;
    size_t n;
    size_t required;
    size_t new_alloc;
    void *ptr;

    assert(irp != NULL);
    assert(handle != NULL);

    f = handle->virtual_file;
    n = irp->write.nbytes;
    data = irp->write.bytes;
    required = handle->offset + n;

    if (required == 0) {
        return S_OK;
    }

    if (f->alloc_length < required) {
        new_alloc = f->alloc_length == 0 ? EWF_DEFAULT_FILE_BUFFER_SIZE : f->alloc_length;

        while (new_alloc < required) {
            if (new_alloc < EWF_DEFAULT_FILE_BUFFER_SIZE) {
                new_alloc = EWF_DEFAULT_FILE_BUFFER_SIZE;
            } else {
                new_alloc *= 2;
            }
        }

        ptr = realloc(f->data, new_alloc);

        if (ptr == NULL) {
            return E_OUTOFMEMORY;
        }

        if (new_alloc > f->alloc_length) {
            memset((uint8_t *) ptr + f->alloc_length, 0, new_alloc - f->alloc_length);
        }

        f->data = ptr;
        f->alloc_length = new_alloc;
    }

    memcpy((uint8_t *) f->data + handle->offset, data, n);
    handle->offset += n;

    if (handle->offset > f->length) {
        f->length = handle->offset;
    }

    return S_OK;
}

static int __cdecl hook_stat64i32(const char *path, struct _stat64i32 *buffer)
{
    wchar_t *wpath;
    const struct ewf_virtual_file *f;
    HRESULT result;
    time_t now;

    if (buffer == NULL || path == NULL) {
        _set_errno(EINVAL);
        return -1;
    }

    wpath = NULL;
    result = atow(path, &wpath);

    if (FAILED(result)) {
        _set_errno(ENOMEM);
        return -1;
    }

    if (!ewf_needs_virtualization(wpath)) {
        free(wpath);
        return next_stat64i32(path, buffer);
    }

    f = ewf_find_virtual_file(wpath);

    if (f == NULL) {
        free(wpath);
        _set_errno(ENOENT);
        return -1;
    }

    now = time(NULL);
    buffer->st_gid = 0;
    buffer->st_atime = now;
    buffer->st_ctime = now;
    buffer->st_dev = 0;
    buffer->st_ino = 0;
    buffer->st_mode = _S_IFREG;
    buffer->st_mtime = now;
    buffer->st_nlink = 1;
    buffer->st_rdev = 0;
    buffer->st_size = (_off_t) f->length;
    buffer->st_uid = 0;

    free(wpath);

    return 0;
}
