#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "board/aime-dll.h"
#include "board/sg-led.h"
#include "board/sg-nfc.h"
#include "board/sg-reader.h"

#include "hook/iohook.h"

#include "hooklib/uart.h"

#include "util/dprintf.h"
#include "util/dump.h"
#include "util/reader_led_ipc.h"

static HRESULT sg_reader_handle_irp(struct irp *irp);
static HRESULT sg_reader_handle_irp_locked(struct irp *irp);
static HRESULT sg_reader_nfc_poll(void *ctx);
static HRESULT sg_reader_nfc_get_aime_id(void *ctx, uint8_t *luid, size_t luid_size);
static HRESULT sg_reader_nfc_get_mifare_block(void *ctx, uint8_t *block, size_t block_size);
static HRESULT sg_reader_nfc_get_felica_id(void *ctx, uint64_t *IDm);
static HRESULT sg_reader_nfc_get_felica_pmm(void *ctx, uint64_t *PMm);
static HRESULT sg_reader_nfc_get_fw_version(void *ctx, uint8_t *version, size_t version_size);
static HRESULT sg_reader_nfc_get_hw_version(void *ctx, char *version, size_t version_size);
static HRESULT sg_reader_nfc_reset(void *ctx);
static void sg_reader_led_set_color(void *ctx, uint8_t r, uint8_t g, uint8_t b);
static void sg_reader_led_ipc_init(void);
static void sg_reader_led_ipc_get_key_path(char *path, size_t count);


static const struct sg_nfc_ops sg_reader_nfc_ops = {
    .poll             = sg_reader_nfc_poll,
    .get_aime_id      = sg_reader_nfc_get_aime_id,
    .get_mifare_block = sg_reader_nfc_get_mifare_block,
    .get_felica_id    = sg_reader_nfc_get_felica_id,
    .get_felica_pmm   = sg_reader_nfc_get_felica_pmm,
    .get_fw_version   = sg_reader_nfc_get_fw_version,
    .get_hw_version   = sg_reader_nfc_get_hw_version,
    .reset            = sg_reader_nfc_reset,
};


static const struct sg_led_ops sg_reader_led_ops = {
    .set_color          = sg_reader_led_set_color,
};

static CRITICAL_SECTION sg_reader_lock;
static bool sg_reader_started;
static HRESULT sg_reader_start_hr;
static struct uart sg_reader_uart;
static uint8_t sg_reader_written_bytes[520];
static uint8_t sg_reader_readable_bytes[520];
static struct sg_nfc sg_reader_nfc;
static struct sg_led sg_reader_led;
static uint8_t sg_reader_latest_led[3];
static struct aime_config sg_reader_cfg;
static struct {
    HANDLE mapping;
    struct reader_led_ipc_shared *shared;
    bool initialized;
} sg_reader_led_ipc;

HRESULT sg_reader_hook_init(
        const struct aime_config *cfg,
        unsigned int port_no,
        HINSTANCE self)
{
    HRESULT hr;

    assert(cfg != NULL);
    assert(self != NULL);

    if (!cfg->enable) {
        return S_FALSE;
    }

    if (cfg->enable == 2) { // Auto-detect when ini does not define reader enable.
        char com_name[10];
        sprintf(com_name, "\\\\.\\COM%d", port_no);
        HANDLE com_device = CreateFile(com_name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (com_device != INVALID_HANDLE_VALUE)
        {
            CloseHandle(com_device);
            return S_FALSE;
        }
    }

    hr = aime_dll_init(&cfg->dll, self);

    if (FAILED(hr)) {
        return hr;
    }

    sg_reader_cfg = *cfg;
    sg_nfc_init(&sg_reader_nfc, 0x00, &sg_reader_nfc_ops, NULL, cfg->disable_lookup);

    sg_led_init(&sg_reader_led, 0x08, &sg_reader_led_ops, NULL);
    memset(sg_reader_latest_led, 0, sizeof(sg_reader_latest_led));
    sg_reader_led_ipc_init();

    InitializeCriticalSection(&sg_reader_lock);

    uart_init(&sg_reader_uart, port_no);
    sg_reader_uart.written.bytes = sg_reader_written_bytes;
    sg_reader_uart.written.nbytes = sizeof(sg_reader_written_bytes);
    sg_reader_uart.readable.bytes = sg_reader_readable_bytes;
    sg_reader_uart.readable.nbytes = sizeof(sg_reader_readable_bytes);
    dprintf("NFC: hook enabled.\n");
    return iohook_push_handler(sg_reader_handle_irp);
}

static void sg_reader_led_ipc_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (sg_reader_led_ipc.initialized) {
        return;
    }

    memset(&sg_reader_led_ipc, 0, sizeof(sg_reader_led_ipc));
    sg_reader_led_ipc_get_key_path(key_path, sizeof(key_path));
    reader_led_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    sg_reader_led_ipc.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*sg_reader_led_ipc.shared),
            mapping_name);

    if (sg_reader_led_ipc.mapping == NULL) {
        sg_reader_led_ipc.initialized = true;
        return;
    }

    error = GetLastError();
    sg_reader_led_ipc.shared = (struct reader_led_ipc_shared *) MapViewOfFile(
            sg_reader_led_ipc.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*sg_reader_led_ipc.shared));

    if (sg_reader_led_ipc.shared == NULL) {
        CloseHandle(sg_reader_led_ipc.mapping);
        sg_reader_led_ipc.mapping = NULL;
        sg_reader_led_ipc.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(sg_reader_led_ipc.shared, 0, sizeof(*sg_reader_led_ipc.shared));
    }

    sg_reader_led_ipc.shared->api_version = READER_LED_IPC_API_VERSION;
    sg_reader_led_ipc.initialized = true;
}

static void sg_reader_led_ipc_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

void sg_reader_get_latest_led_color(uint8_t *rgb, size_t nbytes)
{
    if (rgb == NULL || nbytes == 0) {
        return;
    }

    memset(rgb, 0, nbytes);

    if (nbytes > sizeof(sg_reader_latest_led)) {
        nbytes = sizeof(sg_reader_latest_led);
    }

    memcpy(rgb, sg_reader_latest_led, nbytes);
}

static HRESULT sg_reader_handle_irp(struct irp *irp)
{
    HRESULT hr;

    assert(irp != NULL);

    if (!uart_match_irp(&sg_reader_uart, irp)) {
        return iohook_invoke_next(irp);
    }

    EnterCriticalSection(&sg_reader_lock);
    hr = sg_reader_handle_irp_locked(irp);
    LeaveCriticalSection(&sg_reader_lock);

    return hr;
}

static HRESULT sg_reader_handle_irp_locked(struct irp *irp)
{
    HRESULT hr;

#if 0
    if (irp->op == IRP_OP_WRITE) {
        dprintf("WRITE:\n");
        dump_const_iobuf(&irp->write);
    }
#endif

#if 0
    if (irp->op == IRP_OP_READ) {
        dprintf("READ:\n");
        dump_iobuf(&sg_reader_uart.readable);
    }
#endif

    if (irp->op == IRP_OP_OPEN) {
        /* Unfortunately the card reader UART gets opened and closed
           repeatedly */

        if (!sg_reader_started) {
            dprintf("NFC: Starting backend DLL\n");
            hr = aime_dll.init();

            sg_reader_started = true;
            sg_reader_start_hr = hr;

            if (FAILED(hr)) {
                dprintf("NFC: Backend error: %x\n", (int) hr);

                return hr;
            }
        } else {
            hr = sg_reader_start_hr;

            if (FAILED(hr)) {
                return hr;
            }
        }
    }

    hr = uart_handle_irp(&sg_reader_uart, irp);

    if (FAILED(hr) || irp->op != IRP_OP_WRITE) {
        return hr;
    }

    sg_nfc_transact(
            &sg_reader_nfc,
            &sg_reader_uart.readable,
            sg_reader_uart.written.bytes,
            sg_reader_uart.written.pos);

    sg_led_transact(
            &sg_reader_led,
            &sg_reader_uart.readable,
            sg_reader_uart.written.bytes,
            sg_reader_uart.written.pos);

    sg_reader_uart.written.pos = 0;

    return hr;
}

static HRESULT sg_reader_nfc_poll(void *ctx)
{
    return aime_dll.nfc_poll(0);
}

static HRESULT sg_reader_nfc_get_aime_id(
        void *ctx,
        uint8_t *luid,
        size_t luid_size)
{
    return aime_dll.nfc_get_aime_id(0, luid, luid_size);
}

static HRESULT sg_reader_nfc_get_mifare_block(
        void *ctx,
        uint8_t *block,
        size_t block_size)
{
    if(aime_dll.nfc_get_mifare_block == NULL)
        return S_FALSE;
    return aime_dll.nfc_get_mifare_block(0, block, block_size);
}

static HRESULT sg_reader_nfc_get_felica_id(void *ctx, uint64_t *IDm)
{
    return aime_dll.nfc_get_felica_id(0, IDm);
}

static HRESULT sg_reader_nfc_get_felica_pmm(void *ctx, uint64_t *PMm)
{
    if (aime_dll.nfc_get_felica_pmm == NULL) {
        return S_FALSE; // Legacy readers do not support this
    }

    HRESULT hr = aime_dll.nfc_get_felica_pmm(0, PMm);
    return hr;
}

static HRESULT sg_reader_nfc_get_fw_version(
        void *ctx,
        uint8_t *version,
        size_t version_size)
{
    (void) ctx;

    if (version == NULL || version_size == 0) {
        return E_INVALIDARG;
    }

    if (sg_reader_cfg.fw_version_set) {
        version[0] = sg_reader_cfg.fw_version;
        return S_OK;
    }

    if (aime_dll.nfc_get_fw_version == NULL) {
        return S_FALSE;
    }

    return aime_dll.nfc_get_fw_version(0, version, version_size);
}

static HRESULT sg_reader_nfc_get_hw_version(
        void *ctx,
        char *version,
        size_t version_size)
{
    size_t copy_len;

    (void) ctx;

    if (version == NULL || version_size == 0) {
        return E_INVALIDARG;
    }

    if (sg_reader_cfg.hw_version_set) {
        memset(version, 0, version_size);
        copy_len = strlen(sg_reader_cfg.hw_version);

        if (copy_len > version_size) {
            copy_len = version_size;
        }

        memcpy(version, sg_reader_cfg.hw_version, copy_len);
        return S_OK;
    }

    if (aime_dll.nfc_get_hw_version == NULL) {
        return S_FALSE;
    }

    return aime_dll.nfc_get_hw_version(0, version, version_size);
}

static HRESULT sg_reader_nfc_reset(void *ctx)
{
    if (aime_dll.nfc_reset == NULL) {
        return S_OK;
    }

    return aime_dll.nfc_reset(0);
}


static void sg_reader_led_set_color(void *ctx, uint8_t r, uint8_t g, uint8_t b)
{
    sg_reader_latest_led[0] = r;
    sg_reader_latest_led[1] = g;
    sg_reader_latest_led[2] = b;

    sg_reader_led_ipc_init();

    if (sg_reader_led_ipc.shared != NULL) {
        sg_reader_led_ipc.shared->api_version = READER_LED_IPC_API_VERSION;
        sg_reader_led_ipc.shared->rgb[0] = r;
        sg_reader_led_ipc.shared->rgb[1] = g;
        sg_reader_led_ipc.shared->rgb[2] = b;
        InterlockedIncrement(&sg_reader_led_ipc.shared->status_seq);
    }

    aime_dll.led_set_color(0, r, g, b);
}
