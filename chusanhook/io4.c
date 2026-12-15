#include <windows.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "board/io4.h"

#include "chusanhook/chuni-dll.h"
#include "util/dprintf.h"
#include "util/ipc.h"

static volatile struct io4_state* ipc_state;

static HRESULT chusan_io4_poll(void* ctx, struct io4_state* state);

static const struct io4_ops chusan_io4_ops = {
    .poll = chusan_io4_poll,
};

HRESULT chusan_io4_hook_init(const struct io4_config* cfg)
{
    HRESULT hr;

    ipc_state = (struct io4_state *) ipc_open_mapping(sizeof(struct io4_state), "amdipc_shm_segatools");
    if (!ipc_state) {
        hr = HRESULT_FROM_WIN32(GetLastError());
        dprintf("USB I/O JVS Compatibility Layer: Failed to initialize IPC: %lx\n", hr);
        return hr;
    }

    io4_hook_init(cfg, &chusan_io4_ops, NULL, L"teaGfx DirectX Release", false);

    return S_OK;
}

static HRESULT chusan_io4_poll(void* ctx, struct io4_state* state)
{
    // ipc_state cast is to silence compiler warning on dropping volatile
    // memcpy is, obviously, going to copy...
    memcpy(state, (void *) ipc_state, sizeof(struct io4_state));
    return S_OK;
}
