#include <windows.h>

#include "aimeio/aimeio.h"
#include "board/aimeipc.h"
#include "util/ipc.h"
#include "util/dprintf.h"

#define AIME2X_INIT_TIMEOUT_MS 10000
#define AIME2X_RPC_TIMEOUT_MS 3000

static volatile aime_ipcdata_t *ipcdata;
static SRWLOCK aime2x_rpc_lock = SRWLOCK_INIT;

static volatile aime_ipcdata_t *ipc_init(void);
static volatile aime_ipcdata_t *ipc_get_mapping(void);

static bool make_rpc(aime_rpc_cmd_t cmd) {
    DWORD start;

    if (ipcdata == NULL) {
        return false;
    }

    start = GetTickCount();
    ipcdata->req = cmd;
    while (ipcdata->resp != cmd) {
        if ((DWORD) (GetTickCount() - start) >= AIME2X_RPC_TIMEOUT_MS) {
            dprintf("Aime2x: RPC %d timed out\n", (int) cmd);
            return false;
        }
        Sleep(1);
    }
    ipcdata->resp = AIME_NOP;
    return true;
}

static volatile aime_ipcdata_t *ipc_get_mapping(void) {
    if (ipcdata) {
        return ipcdata;
    }

    ipcdata = ipc_open_mapping(sizeof(aime_ipcdata_t), AIME_SHM_NAME);
    if (!ipcdata) {
        dprintf("Aime2x: Cannot open IPC shm\n");
        return NULL;
    }

    return ipcdata;
}

static volatile aime_ipcdata_t *ipc_init(void) {
    wchar_t path[MAX_PATH];

    if (!ipc_get_mapping()) {
        return NULL;
    }

    if (ipcdata->state == AIME_STATE_OPEN) {
        return ipcdata;
    }

    wcsncpy_s(
            path,
            _countof(path),
            (const wchar_t *) ipcdata->path,
            _TRUNCATE);

    memset((void *)ipcdata, 0, sizeof(*ipcdata));
    wcsncpy_s(
            (wchar_t *) ipcdata->path,
            _countof(ipcdata->path),
            path,
            _TRUNCATE);
    dprintf("Aime2x: Starting provider for %S\n", ipcdata->path);
    ipcdata->state = AIME_STATE_START;
    dprintf("Aime2x: Waiting for AIME provider\n");
    {
        DWORD start = GetTickCount();
        while (ipcdata->state != AIME_STATE_OPEN) {
            if (ipcdata->state == AIME_STATE_ERROR) {
                dprintf("Aime2x: Proxy process failed to load aimeio: %x\n",
                    ipcdata->init.ret);
                ipc_close_mapping(ipcdata);
                ipcdata = NULL;
                return NULL;
            }
            if ((DWORD) (GetTickCount() - start) >= AIME2X_INIT_TIMEOUT_MS) {
                dprintf("Aime2x: Timed out waiting for AIME provider\n");
                ipc_close_mapping(ipcdata);
                ipcdata = NULL;
                return NULL;
            }
            Sleep(1);
        }
    }
    return ipcdata;
}

__declspec(dllexport) void aime_io_set_proxy_path(const wchar_t *path) {
    if (!ipc_get_mapping()) {
        return;
    }

    if (ipcdata->state == AIME_STATE_OPEN) {
        dprintf("Aime2x: Cannot change proxy path after provider is open\n");
        return;
    }

    memset((void *)ipcdata, 0, sizeof(*ipcdata));
    wcsncpy_s(
            (wchar_t *) ipcdata->path,
            _countof(ipcdata->path),
            path != NULL ? path : L"",
            _TRUNCATE);
    dprintf("Aime2x: Proxy path set to %S\n", ipcdata->path);
}

uint16_t aime_io_get_api_version(void) {
    uint16_t ver = 0;
    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipc_init() && make_rpc(AIME_GET_VERSION)) {
        ver = ipcdata->get_version.version;
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);
    return ver;
}

HRESULT aime_io_init(void) {
    HRESULT hr = E_FAIL;
    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipc_init() && make_rpc(AIME_INIT)) {
        hr = ipcdata->init.ret;
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);
    return hr;
}

HRESULT aime_io_nfc_poll(uint8_t unit_no) {
    HRESULT hr = E_FAIL;
    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->nfc_poll.unit_no = unit_no;
        if (make_rpc(AIME_NFC_POLL)) {
            hr = ipcdata->nfc_poll.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);
    return hr;
}

HRESULT aime_io_nfc_get_aime_id(
        uint8_t unit_no,
        uint8_t *luid,
        size_t luid_size) {
    HRESULT hr = S_FALSE;
    assert(luid != NULL);
    assert(luid_size <= sizeof(ipcdata->get_aime_id.luid));

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_aime_id.unit_no = unit_no;
        ipcdata->get_aime_id.luid_size = luid_size;
        if (make_rpc(AIME_NFC_GET_AIME_ID)) {
            memcpy(luid, (uint8_t *)ipcdata->get_aime_id.luid, luid_size);
            hr = ipcdata->get_aime_id.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}

HRESULT aime_io_nfc_get_mifare_block(
        uint8_t unit_no,
        uint8_t *block,
        size_t block_size) {
    HRESULT hr = S_FALSE;
    assert(block != NULL);
    assert(block_size <= sizeof(ipcdata->get_mifare_block.block));

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_mifare_block.unit_no = unit_no;
        ipcdata->get_mifare_block.block_size = block_size;
        if (make_rpc(AIME_NFC_GET_MIFARE_BLOCK)) {
            memcpy(block, (uint8_t *)ipcdata->get_mifare_block.block, block_size);
            hr = ipcdata->get_mifare_block.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}

HRESULT aime_io_nfc_get_felica_id(uint8_t unit_no, uint64_t *IDm) {
    HRESULT hr = S_FALSE;
    assert(IDm != NULL);

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_felica_id.unit_no = unit_no;
        if (make_rpc(AIME_NFC_GET_FELICA_ID)) {
            *IDm = ipcdata->get_felica_id.IDm;
            hr = ipcdata->get_felica_id.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}

HRESULT aime_io_nfc_get_felica_pmm(uint8_t unit_no, uint64_t *PMm) {
    HRESULT hr = S_FALSE;
    assert(PMm != NULL);

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_felica_pmm.unit_no = unit_no;
        if (make_rpc(AIME_NFC_GET_FELICA_PMM)) {
            *PMm = ipcdata->get_felica_pmm.PMm;
            hr = ipcdata->get_felica_pmm.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}

HRESULT aime_io_nfc_get_fw_version(
        uint8_t unit_no,
        uint8_t *version,
        size_t version_size)
{
    HRESULT hr = S_FALSE;
    assert(version != NULL);
    assert(version_size <= sizeof(ipcdata->get_fw_version.version));

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_fw_version.unit_no = unit_no;
        ipcdata->get_fw_version.version_size = (uint32_t) version_size;
        if (make_rpc(AIME_NFC_GET_FW_VERSION)) {
            memcpy(version, (uint8_t *) ipcdata->get_fw_version.version, version_size);
            hr = ipcdata->get_fw_version.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}

HRESULT aime_io_nfc_get_hw_version(
        uint8_t unit_no,
        char *version,
        size_t version_size)
{
    HRESULT hr = S_FALSE;
    assert(version != NULL);
    assert(version_size <= sizeof(ipcdata->get_hw_version.version));

    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->get_hw_version.unit_no = unit_no;
        ipcdata->get_hw_version.version_size = (uint32_t) version_size;
        if (make_rpc(AIME_NFC_GET_HW_VERSION)) {
            memcpy(version, (char *) ipcdata->get_hw_version.version, version_size);
            hr = ipcdata->get_hw_version.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);

    return hr;
}


void aime_io_led_set_color(uint8_t unit_no, uint8_t r, uint8_t g, uint8_t b) {
    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->led_set_color.unit_no = unit_no;
        ipcdata->led_set_color.r = r;
        ipcdata->led_set_color.g = g;
        ipcdata->led_set_color.b = b;
        make_rpc(AIME_LED_SET_COLOR);
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);
}

HRESULT aime_io_nfc_reset(uint8_t unit_no) {
    HRESULT hr = E_FAIL;
    AcquireSRWLockExclusive(&aime2x_rpc_lock);
    if (ipcdata != NULL) {
        ipcdata->nfc_reset.unit_no = unit_no;
        if (make_rpc(AIME_NFC_RESET)) {
            hr = ipcdata->nfc_reset.ret;
        }
    }
    ReleaseSRWLockExclusive(&aime2x_rpc_lock);
    return hr;
}

HRESULT aime_io_nfc_radio_on(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_radio_off(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_to_update_mode(uint8_t unit_no)
{
    (void) unit_no;
    return S_OK;
}

HRESULT aime_io_nfc_send_hex_data(
        uint8_t unit_no,
        const uint8_t *payload,
        size_t payload_size,
        uint8_t *status_out)
{
    (void) unit_no;
    (void) payload;
    (void) payload_size;

    if (status_out != NULL) {
        *status_out = 0;
    }

    return S_FALSE;
}

void aime_io_vfd_set_text(
        const uint8_t *text,
        size_t text_len,
        const struct aime_io_vfd_state *state)
{
    (void) text;
    (void) text_len;
    (void) state;
}

void aime_io_vfd_set_state(const struct aime_io_vfd_state *state)
{
    (void) state;
}
