#include <windows.h>
#include <stdbool.h>
#include <stddef.h>

#include "ipc.h"
#include "util/dprintf.h"

#define IPC_MAX_MAPPINGS 64

struct ipc_mapping_slot {
    void *view;
    HANDLE handle;
};

static SRWLOCK ipc_mapping_lock = SRWLOCK_INIT;
static struct ipc_mapping_slot ipc_mapping_slots[IPC_MAX_MAPPINGS];

volatile void *ipc_open_mapping(DWORD size, const char *name)
{
    HANDLE handle;
    void *view;
    size_t i;
    bool stored = false;

    handle = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            size,
            name);
    if (handle == NULL) {
        dprintf("IPC: CreateFileMapping failed for %s: %lu\n",
                name != NULL ? name : "(null)",
                GetLastError());
        return NULL;
    }

    view = MapViewOfFile(
            handle,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            size);
    if (view == NULL) {
        dprintf("IPC: MapViewOfFile failed for %s: %lu\n",
                name != NULL ? name : "(null)",
                GetLastError());
        CloseHandle(handle);
        return NULL;
    }

    AcquireSRWLockExclusive(&ipc_mapping_lock);
    for (i = 0; i < IPC_MAX_MAPPINGS; i++) {
        if (ipc_mapping_slots[i].view == NULL) {
            ipc_mapping_slots[i].view = view;
            ipc_mapping_slots[i].handle = handle;
            stored = true;
            break;
        }
    }
    ReleaseSRWLockExclusive(&ipc_mapping_lock);

    if (!stored) {
        dprintf("IPC: Mapping table full, cannot track mapping %s\n",
                name != NULL ? name : "(null)");
        UnmapViewOfFile(view);
        CloseHandle(handle);
        return NULL;
    }

    return view;
}

void ipc_close_mapping(volatile void *mapped)
{
    HANDLE handle = NULL;
    size_t i;

    if (mapped == NULL) {
        return;
    }

    AcquireSRWLockExclusive(&ipc_mapping_lock);
    for (i = 0; i < IPC_MAX_MAPPINGS; i++) {
        if (ipc_mapping_slots[i].view == (const void *) mapped) {
            handle = ipc_mapping_slots[i].handle;
            ipc_mapping_slots[i].view = NULL;
            ipc_mapping_slots[i].handle = NULL;
            break;
        }
    }
    ReleaseSRWLockExclusive(&ipc_mapping_lock);

    UnmapViewOfFile((LPCVOID) mapped);
    if (handle != NULL) {
        CloseHandle(handle);
    }
}
