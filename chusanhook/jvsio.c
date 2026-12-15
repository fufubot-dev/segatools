#include <windows.h>

#include <process.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "board/io4.h"

#include "chusanhook/chuni-dll.h"
#include "util/dprintf.h"
#include "util/ipc.h"

static unsigned int __stdcall chusan_jvsio_thread_proc(void *ctx);
static HRESULT chusan_jvsio_poll(void* ctx, volatile struct io4_state* state);
static volatile struct io4_state *ipc_state;
static bool jvsio_active;
static uint8_t jvsio_last_beams;
static volatile LONG jvsio_overlay_test_until;
static volatile LONG jvsio_overlay_service_until;
static volatile LONG jvsio_overlay_coin_count;

struct chunithm_jvs_ir_mask {
    uint16_t p1;
    uint16_t p2;
};

// Incorrect IR beam mappings retained for backward compatibility
static const struct chunithm_jvs_ir_mask chunithm_jvs_ir_masks_v1[] = {
    { 0, 1 << 13 },
    { 1 << 13, 0 },
    { 0, 1 << 12 },
    { 1 << 12, 0 },
    { 0, 1 << 11 },
    { 1 << 11, 0 },
};

static const struct chunithm_jvs_ir_mask chunithm_jvs_ir_masks[] = {
    { 1 << 13, 0 },
    { 0, 1 << 13 },
    { 1 << 12, 0 },
    { 0, 1 << 12 },
    { 1 << 11, 0 },
    { 0, 1 << 11 },
};

static const struct chunithm_jvs_ir_mask *chuniio_ir_masks;

HRESULT chusan_jvsio_init()
{
    HRESULT hr;

    ipc_state = (struct io4_state *) ipc_open_mapping(sizeof(struct io4_state), "amdipc_shm_segatools");
    if (!ipc_state) {
        hr = HRESULT_FROM_WIN32(GetLastError());
        dprintf("Chusan JVS I/O Compatibility Layer: Failed to initialize IPC: %lx\n", hr);
        return hr;
    }
    memset((void *) ipc_state, 0, sizeof(struct io4_state));

    assert(chuni_dll.jvs_init != NULL);

    dprintf("JVS I/O: Starting IO backend\n");
    hr = chuni_dll.jvs_init();

    if (FAILED(hr)) {
        dprintf("JVS I/O: Backend error, I/O disconnected: %x\n", (int)hr);
        jvsio_active = false;
        return hr;
    }

    jvsio_active = true;

    if (chuni_dll.api_version >= 0x0101) {
        // Use correct mapping
        chuniio_ir_masks = chunithm_jvs_ir_masks;
    } else {
        // Use backwards-compatible incorrect mapping
        chuniio_ir_masks = chunithm_jvs_ir_masks_v1;
    }

    // Start polling thread
    _beginthreadex(
        NULL,
        0,
        chusan_jvsio_thread_proc,
        NULL,
        0,
        NULL
    );

    return S_OK;
}

static HRESULT chusan_jvsio_poll(void* ctx, volatile struct io4_state* state)
{
    // Without synchronization, IPC state must stay valid any time, meaning
    // no field of state can ever contain intermediate values
    uint16_t button0, button1, coins;

    uint8_t opbtn;
    uint8_t beams;
    size_t i;

    button0 = 0;
    button1 = 0;
    opbtn = 0;
    beams = 0;

    chuni_dll.jvs_poll(&opbtn, &beams);
    chuni_dll.jvs_read_coin_counter(&coins);
    jvsio_last_beams = beams;

    if (opbtn & 0x01 || GetTickCount() < (DWORD) jvsio_overlay_test_until) {
        button0 |= IO4_BUTTON_TEST;
    }

    if (opbtn & 0x02 || GetTickCount() < (DWORD) jvsio_overlay_service_until) {
        button0 |= IO4_BUTTON_SERVICE;
    }

    for (i = 0; i < 6; i++) {
        /* Beam "press" is active-low hence the ~ */
        if (~beams & (1 << i)) {
            button0 |= chuniio_ir_masks[i].p1;
            button1 |= chuniio_ir_masks[i].p2;
        }
    }

    // Copy values into io4 state
    state->buttons[0] = button0;
    state->buttons[1] = button1;
    // Coin format is not confirmed. Likely not BE, but incrementing hi-byte
    // works up to 256 coins, which shouldn't be a problem unless you never exit
    // the game. Still better than service button though.
    coins = (uint16_t) (coins + (uint16_t) jvsio_overlay_coin_count);
    state->chutes[0] = (coins << 8) | (coins >> 8);

    return S_OK;
}

static unsigned int __stdcall chusan_jvsio_thread_proc(void *ctx)
{
    while (1) {
        chusan_jvsio_poll(ctx, ipc_state);
        Sleep(1);
    }

    return 1;
}

bool chusan_jvsio_is_active(void)
{
    return jvsio_active;
}

bool chusan_jvsio_ipc_is_connected(void)
{
    return ipc_state != NULL;
}

const volatile struct io4_state *chusan_jvsio_get_ipc_state(void)
{
    return ipc_state;
}

uint8_t chusan_jvsio_get_beams(void)
{
    return jvsio_last_beams;
}

void chusan_jvsio_pulse_test(void)
{
    InterlockedExchange(&jvsio_overlay_test_until, (LONG) (GetTickCount() + 300));
}

void chusan_jvsio_pulse_service(void)
{
    InterlockedExchange(&jvsio_overlay_service_until, (LONG) (GetTickCount() + 300));
}

void chusan_jvsio_add_coin(void)
{
    InterlockedIncrement(&jvsio_overlay_coin_count);
}
