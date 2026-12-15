#include <windows.h>

#include <devioctl.h>
#include <hidclass.h>
#include <setupapi.h>

#include <assert.h>
#include <process.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "board/config.h"
#include "board/guid.h"
#include "board/io4.h"

#include "hook/iobuf.h"
#include "hook/iohook.h"

#include "hooklib/setupapi.h"

#include "util/async.h"
#include "util/dprintf.h"
#include "util/fg-detect.h"

#pragma pack(push, 1)

enum {
    IO4_CMD_SET_COMM_TIMEOUT   = 0x01,
    IO4_CMD_SET_SAMPLING_COUNT = 0x02,
    IO4_CMD_CLEAR_BOARD_STATUS = 0x03,
    IO4_CMD_SET_GENERAL_OUTPUT = 0x04,
    IO4_CMD_SET_PWM_OUTPUT     = 0x05,
    IO4_CMD_CHUSAN_LIGHTGATE   = 0x41,
    IO4_CMD_UPDATE_FIRMWARE    = 0x85,
};

struct io4_report_in {
    uint8_t report_id;
    uint16_t adcs[8];
    uint16_t spinners[4];
    uint16_t chutes[2];
    uint16_t buttons[2];
    uint8_t system_status;
    uint8_t usb_status;
    uint8_t unknown[29];
};

static_assert(sizeof(struct io4_report_in) == 0x40, "IO4 IN report size");

struct io4_report_out {
    uint8_t report_id;
    uint8_t cmd;
    uint8_t payload[62];
};

static_assert(sizeof(struct io4_report_out) == 0x40, "IO4 OUT report size");

#pragma pack(pop)


static HRESULT io4_handle_irp(struct irp *irp);
static HRESULT io4_handle_open(struct irp *irp);
static HRESULT io4_handle_close(struct irp *irp);
static HRESULT io4_handle_read(struct irp *irp);
static HRESULT io4_handle_write(struct irp *irp);
static HRESULT io4_handle_ioctl(struct irp *irp);

static HRESULT io4_ioctl_get_manufacturer_string(struct irp *irp);
static HRESULT io4_ioctl_get_product_string(struct irp *irp);

static HRESULT io4_async_poll(void *ctx, struct irp *irp);
static void io4_passthrough_init(bool enable);
static unsigned int __stdcall io4_passthrough_thread_proc(void *ctx);
static bool io4_passthrough_find_device_path(wchar_t *out, size_t out_cch);
static bool io4_passthrough_path_matches(const wchar_t *path);
static void io4_passthrough_merge(struct io4_state *state);

/* Device node path must contain substring "vid_0ca3" (case-insensitive). */
static const wchar_t io4_path[] = L"$io4\\vid_0ca3";

static const wchar_t io4_manf[] = L"SEGA";
static const wchar_t io4_prod[] =
        /* "Product" (N.B. numbers are in hex) */

        L"I/O CONTROL BD;"          /* Board type */
        L"15257;"                   /* Board number */
        L"01;"                      /* "Mode" (prob. USB vs JVS?) */
        L"90;"                      /* Firmware revision */
        L"1831;"                    /* Firmware checksum */
        L"6679A;"                   /* "Custom chip no" */
        L"00;"                      /* "Config" */

        /* "Function" (N.B. all values are in hex) */

        L"GOUT=14_"                 /* General-purpose output */
        L"ADIN=8,E_"                /* ADC inputs */
        L"ROTIN=4_"                 /* Rotary inputs */
        L"COININ=2_"                /* Coin inputs */
        L"SWIN=2,E_"                /* Switch inputs */
        L"UQ1=41,6"                 /* "Unique function 1" */
        ;

static HANDLE io4_fd;
static struct async io4_async;
static uint8_t io4_system_status;
static const struct io4_ops *io4_ops;
static void *io4_ops_ctx;
static struct io4_state io4_prev_state;
static bool io4_foreground_only;
static bool io4_foreground_keyboard_only;
static bool io4_passthrough_enabled;
static CRITICAL_SECTION io4_passthrough_lock;
static bool io4_passthrough_lock_initted;
static bool io4_passthrough_valid;
static struct io4_state io4_passthrough_state;

HRESULT io4_hook_init(
        const struct io4_config *cfg,
        const struct io4_ops *ops,
        void *ctx,
        const wchar_t *window_name,
        bool window_name_is_partial_match)
{
    HRESULT hr;

    assert(cfg != NULL);
    assert(ops != NULL);

    if (!cfg->enable) {
        return S_FALSE;
    }

    async_init(&io4_async, NULL);

    hr = iohook_open_nul_fd(&io4_fd);

    if (FAILED(hr)) {
        return hr;
    }

    if (window_name != NULL && cfg->foreground_only) {
        fgdet_init(window_name, window_name_is_partial_match);
    }

    io4_ops = ops;
    io4_ops_ctx = ctx;
    io4_foreground_only = cfg->foreground_only;
    io4_foreground_keyboard_only = cfg->foreground_keyboard_only;
    io4_passthrough_enabled = cfg->passthrough;
    io4_system_status = 0x02; /* idk */
    memset(&io4_prev_state, 0, sizeof(io4_prev_state));
    io4_passthrough_init(cfg->passthrough);
    iohook_push_handler(io4_handle_irp);

    hr = setupapi_add_phantom_dev(&hid_guid, io4_path);

    if (FAILED(hr)) {
        return hr;
    }

    return S_OK;
}

static HRESULT io4_handle_irp(struct irp *irp)
{
    assert(irp != NULL);

    if (irp->op != IRP_OP_OPEN && irp->fd != io4_fd) {
        return iohook_invoke_next(irp);
    }

    switch (irp->op) {
    case IRP_OP_OPEN:   return io4_handle_open(irp);
    case IRP_OP_CLOSE:  return io4_handle_close(irp);
    case IRP_OP_READ:   return io4_handle_read(irp);
    case IRP_OP_WRITE:  return io4_handle_write(irp);
    case IRP_OP_IOCTL:  return io4_handle_ioctl(irp);
    default:            return HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION);
    }
}

static HRESULT io4_handle_open(struct irp *irp)
{
    if (wcscmp(irp->open_filename, io4_path) != 0) {
        return iohook_invoke_next(irp);
    }

    dprintf("USB I/O: Device opened\n");
    irp->fd = io4_fd;

    return S_OK;
}

static HRESULT io4_handle_close(struct irp *irp)
{
    dprintf("USB I/O: Device closed\n");

    return S_OK;
}

static HRESULT io4_handle_read(struct irp *irp)
{
    /* The amdaemon USBIO driver will continuously poll the IO until the IO
       call returns an async operation in progress. We have to return and then
       signal the OVERLAPPED event object "a little bit later" in order to avoid
       an infinite loop. */

    return async_submit(&io4_async, irp, io4_async_poll);
}

static HRESULT io4_handle_write(struct irp *irp)
{
    struct io4_report_out out;
    HRESULT hr;

    hr = iobuf_read(&irp->write, &out, sizeof(out));

    if (FAILED(hr)) {
        return hr;
    }

    if (out.report_id != 0x10) {
        dprintf("USB I/O: OUT Report ID is incorrect");

        return E_FAIL;
    }

    switch (out.cmd) {
    case IO4_CMD_SET_COMM_TIMEOUT:
        dprintf("USB I/O: Set comm timeout\n");

        // Ongeki Summer expects the system status to be 0x30 at this point
        io4_system_status = 0x30;

        return S_OK;

    case IO4_CMD_SET_SAMPLING_COUNT:
        dprintf("USB I/O: Set sampling count\n");

        // Ongeki Summer expects the system status to be 0x30 at this point
        io4_system_status = 0x30;

        return S_OK;

    case IO4_CMD_CLEAR_BOARD_STATUS:
        dprintf("USB I/O: Clear board status\n");
        io4_system_status = 0x00;

        return S_OK;

    case IO4_CMD_SET_GENERAL_OUTPUT:
        dprintf("USB I/O: GPIO Out\n");
        if(io4_ops->write_gpio == NULL)
            return S_OK;
        return io4_ops->write_gpio(io4_ops_ctx, out.payload);

    case IO4_CMD_SET_PWM_OUTPUT:
        dprintf("USB I/O: PWM Out\n");

        return S_OK;

    case IO4_CMD_UPDATE_FIRMWARE:
        dprintf("USB I/O: Update firmware..?\n");

        return E_FAIL;

    case IO4_CMD_CHUSAN_LIGHTGATE:
        // Ok to ignore
        // payload[4:6] = {B, R, G}
        return S_OK;

    default:
        dprintf("USB I/O: Unknown command %02x\n", out.cmd);

        return E_FAIL;
    }
}

static HRESULT io4_handle_ioctl(struct irp *irp)
{
    switch (irp->ioctl) {
    case IOCTL_HID_GET_MANUFACTURER_STRING:
        return io4_ioctl_get_manufacturer_string(irp);

    case IOCTL_HID_GET_PRODUCT_STRING:
        return io4_ioctl_get_product_string(irp);

    case IOCTL_HID_GET_INPUT_REPORT:
        dprintf("USB I/O: Control IN (untested!!)\n");

        return io4_handle_read(irp);

    case IOCTL_HID_SET_OUTPUT_REPORT:
        dprintf("USB I/O: Control OUT (untested!!)\n");

        return io4_handle_write(irp);

    default:
        dprintf("USB I/O: Unknown ioctl %#08x, write %i read %i\n",
                irp->ioctl,
                (int) irp->write.nbytes,
                (int) irp->read.nbytes);

        return HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION);
    }
}

static HRESULT io4_ioctl_get_manufacturer_string(struct irp *irp)
{
    dprintf("USB I/O: Get manufacturer string\n");

    if (irp->read.nbytes < sizeof(io4_manf)) {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    memcpy(irp->read.bytes, io4_manf, sizeof(io4_manf));
    irp->read.pos = sizeof(io4_manf);

    return S_OK;
}

static HRESULT io4_ioctl_get_product_string(struct irp *irp)
{
    dprintf("USB I/O: Get product string\n");

    if (irp->read.nbytes < sizeof(io4_prod)) {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    memcpy(irp->read.bytes, io4_prod, sizeof(io4_prod));
    irp->read.pos = sizeof(io4_prod);

    return S_OK;
}

static HRESULT io4_async_poll(void *ctx, struct irp *irp)
{
    struct io4_report_in in;
    struct io4_state state;
    HRESULT hr;
    size_t i;

    /* Delay long enough for the instigating thread in amdaemon to be satisfied
       that all queued-up reports have been drained. */

    Sleep(1);

    /* Call into ops to poll the underlying inputs */

    fgdet_poll();

    if (!io4_foreground_only
            || fgdet_in_foreground()
            || io4_foreground_keyboard_only) {
        memset(&state, 0, sizeof(state));
        hr = io4_ops->poll(io4_ops_ctx, &state);

        if (FAILED(hr)) {
            return hr;
        }

        memcpy(&io4_prev_state, &state, sizeof(state));
    } else {
        state = io4_prev_state;
    }

    io4_passthrough_merge(&state);

    /* Construct IN report. Values are all little-endian, unlike JVS. */

    memset(&in, 0, sizeof(in));
    in.report_id = 0x01;
    in.system_status = io4_system_status;

    for (i = 0 ; i < 8 ; i++) {
        in.adcs[i] = state.adcs[i];
    }

    for (i = 0 ; i < 4 ; i++) {
        in.spinners[i] = state.spinners[i];
    }

    for (i = 0 ; i < 2 ; i++) {
        in.chutes[i] = state.chutes[i];
    }

    for (i = 0 ; i < 2 ; i++) {
        in.buttons[i] = state.buttons[i];
    }

    return iobuf_write(&irp->read, &in, sizeof(in));
}

static void io4_passthrough_init(bool enable)
{
    uintptr_t thread;

    if (!enable) {
        return;
    }

    if (!io4_passthrough_lock_initted) {
        InitializeCriticalSection(&io4_passthrough_lock);
        io4_passthrough_lock_initted = true;
    }

    thread = _beginthreadex(
            NULL,
            0,
            io4_passthrough_thread_proc,
            NULL,
            0,
            NULL);

    if (thread == 0) {
        dprintf("USB I/O: IO4 passthrough thread start failed\n");
        return;
    }

    CloseHandle((HANDLE) thread);
}

static unsigned int __stdcall io4_passthrough_thread_proc(void *ctx)
{
    wchar_t path[MAX_PATH * 4];
    uint8_t report[sizeof(struct io4_report_in)];
    struct io4_report_in *in;
    HANDLE fd;
    DWORD nread;

    (void) ctx;

    if (!io4_passthrough_find_device_path(path, _countof(path))) {
        dprintf("USB I/O: IO4 passthrough enabled but no real VID_0CA3 HID found\n");
        return 0;
    }

    fd = CreateFileW(
            path,
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_EXISTING,
            0,
            NULL);

    if (fd == INVALID_HANDLE_VALUE) {
        dprintf("USB I/O: IO4 passthrough open failed: %lu\n", GetLastError());
        return 0;
    }

    dprintf("USB I/O: IO4 passthrough opened %S\n", path);

    while (io4_passthrough_enabled) {
        nread = 0;
        memset(report, 0, sizeof(report));

        if (!ReadFile(fd, report, sizeof(report), &nread, NULL)) {
            dprintf("USB I/O: IO4 passthrough read failed: %lu\n", GetLastError());
            Sleep(1000);
            continue;
        }

        if (nread < sizeof(*in)) {
            continue;
        }

        in = (struct io4_report_in *) report;

        if (in->report_id != 0x01) {
            continue;
        }

        EnterCriticalSection(&io4_passthrough_lock);
        memcpy(io4_passthrough_state.adcs, in->adcs, sizeof(io4_passthrough_state.adcs));
        memcpy(io4_passthrough_state.spinners, in->spinners, sizeof(io4_passthrough_state.spinners));
        memcpy(io4_passthrough_state.chutes, in->chutes, sizeof(io4_passthrough_state.chutes));
        memcpy(io4_passthrough_state.buttons, in->buttons, sizeof(io4_passthrough_state.buttons));
        io4_passthrough_valid = true;
        LeaveCriticalSection(&io4_passthrough_lock);
    }

    CloseHandle(fd);

    return 0;
}

static bool io4_passthrough_find_device_path(wchar_t *out, size_t out_cch)
{
    HDEVINFO devs;
    SP_DEVICE_INTERFACE_DATA iface;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
    DWORD index;
    DWORD required;
    bool found;

    assert(out != NULL);
    assert(out_cch > 0);

    out[0] = L'\0';
    found = false;
    detail = NULL;
    devs = SetupDiGetClassDevsW(
            &hid_guid,
            NULL,
            NULL,
            DIGCF_DEVICEINTERFACE | DIGCF_PRESENT);

    if (devs == INVALID_HANDLE_VALUE) {
        return false;
    }

    for (index = 0; !found; index++) {
        memset(&iface, 0, sizeof(iface));
        iface.cbSize = sizeof(iface);

        if (!SetupDiEnumDeviceInterfaces(devs, NULL, &hid_guid, index, &iface)) {
            break;
        }

        required = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &iface, NULL, 0, &required, NULL);

        if (required == 0) {
            continue;
        }

        detail = malloc(required);

        if (detail == NULL) {
            break;
        }

        memset(detail, 0, required);
        detail->cbSize = sizeof(*detail);

        if (SetupDiGetDeviceInterfaceDetailW(
                devs,
                &iface,
                detail,
                required,
                NULL,
                NULL) &&
                io4_passthrough_path_matches(detail->DevicePath)) {
            wcsncpy(out, detail->DevicePath, out_cch - 1);
            out[out_cch - 1] = L'\0';
            found = true;
        }

        free(detail);
        detail = NULL;
    }

    SetupDiDestroyDeviceInfoList(devs);

    return found;
}

static bool io4_passthrough_path_matches(const wchar_t *path)
{
    const wchar_t needle[] = L"vid_0ca3";
    size_t i;
    size_t j;

    if (path == NULL || path[0] == L'\0') {
        return false;
    }

    if (wcsncmp(path, io4_path, wcslen(io4_path)) == 0) {
        return false;
    }

    for (i = 0; path[i] != L'\0'; i++) {
        for (j = 0; needle[j] != L'\0'; j++) {
            if (path[i + j] == L'\0' ||
                    towlower(path[i + j]) != needle[j]) {
                break;
            }
        }

        if (needle[j] == L'\0') {
            return true;
        }
    }

    return false;
}

static void io4_passthrough_merge(struct io4_state *state)
{
    struct io4_state passthrough;
    size_t i;

    assert(state != NULL);

    if (!io4_passthrough_enabled ||
            !io4_passthrough_lock_initted ||
            !io4_passthrough_valid) {
        return;
    }

    EnterCriticalSection(&io4_passthrough_lock);
    passthrough = io4_passthrough_state;
    LeaveCriticalSection(&io4_passthrough_lock);

    for (i = 0; i < _countof(state->adcs); i++) {
        if (passthrough.adcs[i] > state->adcs[i]) {
            state->adcs[i] = passthrough.adcs[i];
        }
    }

    for (i = 0; i < _countof(state->spinners); i++) {
        if (passthrough.spinners[i] > state->spinners[i]) {
            state->spinners[i] = passthrough.spinners[i];
        }
    }

    for (i = 0; i < _countof(state->chutes); i++) {
        if (passthrough.chutes[i] > state->chutes[i]) {
            state->chutes[i] = passthrough.chutes[i];
        }
    }

    for (i = 0; i < _countof(state->buttons); i++) {
        state->buttons[i] |= passthrough.buttons[i];
    }
}
