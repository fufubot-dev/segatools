#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board/felica-lookup.h"
#include "board/sg-cmd.h"
#include "board/sg-nfc.h"
#include "board/sg-nfc-cmd.h"

#include "iccard/aime.h"
#include "iccard/felica.h"

#include <process.h>

#include "util/card_overlay_ipc.h"
#include "util/dprintf.h"
#include "util/dump.h"

#define MIFARE_BLOCK_SIZE 32
#define ACCESS_CODE_SIZE 10

static HRESULT sg_nfc_dispatch(
    void *ctx,
    const void *v_req,
    void *v_res);

static HRESULT sg_nfc_cmd_reset(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_res_header *res);

static HRESULT sg_nfc_cmd_get_fw_version(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_get_fw_version *res);

static HRESULT sg_nfc_cmd_get_hw_version(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_get_hw_version *res);

static HRESULT sg_nfc_cmd_poll(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_poll *res);

static HRESULT sg_nfc_poll_aime(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_mifare *mifare);

static HRESULT sg_nfc_poll_mifare(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_mifare *mifare);

static HRESULT sg_nfc_poll_felica(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_felica *felica);

static HRESULT sg_nfc_cmd_mifare_read_block(
    struct sg_nfc *nfc,
    const struct sg_nfc_req_mifare_read_block *req,
    struct sg_nfc_res_mifare_read_block *res);

static HRESULT sg_nfc_cmd_felica_encap(
    struct sg_nfc *nfc,
    const struct sg_nfc_req_felica_encap *req,
    struct sg_nfc_res_felica_encap *res);

static HRESULT sg_nfc_cmd_dummy(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_res_header *res);

struct sg_nfc_card_overlay_state {
    HANDLE mapping;
    struct card_overlay_ipc_shared *shared;
    bool initialized;
};

static struct sg_nfc_card_overlay_state sg_nfc_card_overlay;

static void sg_nfc_card_overlay_init(void);
static void sg_nfc_card_overlay_get_key_path(char *path, size_t count);
static void sg_nfc_card_overlay_format_hex(
    const uint8_t *bytes,
    size_t nbytes,
    char *out,
    size_t out_count);
static void sg_nfc_card_overlay_publish_aime(const uint8_t *luid);
static void sg_nfc_card_overlay_publish_mifare(const uint8_t *block, size_t nbytes);
static void sg_nfc_card_overlay_publish_felica(uint64_t idm, uint64_t pmm);
static void sg_nfc_card_overlay_clear_felica_details(void);
static struct seen_card *sg_nfc_find_seen_card(const char *idm_str);
static LONG sg_nfc_card_overlay_resolve_source(LONG card_type);

static unsigned __stdcall felica_lookup_thread(void *arg);
char *minime_h2d(const char *hex_str);

static bool lookup_active = false;
static char last_lookup_idm[17]; /* IDm that triggered the current/last lookup */
static char lookup_pending_idm[17];
static char lookup_pending_pmm[17];
static char lookup_result_access_code[21]; /* log-only result */

struct seen_card {
    char idm[17];
    char access_code[21];
    bool has_access_code;
};

static struct seen_card seen_cards[4];
static size_t seen_cards_count = 0;

static void sg_nfc_card_overlay_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (sg_nfc_card_overlay.initialized) {
        return;
    }

    memset(&sg_nfc_card_overlay, 0, sizeof(sg_nfc_card_overlay));
    sg_nfc_card_overlay_get_key_path(key_path, sizeof(key_path));
    card_overlay_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    sg_nfc_card_overlay.mapping = CreateFileMappingA(
        INVALID_HANDLE_VALUE,
        NULL,
        PAGE_READWRITE,
        0,
        sizeof(*sg_nfc_card_overlay.shared),
        mapping_name);

    if (sg_nfc_card_overlay.mapping == NULL) {
        sg_nfc_card_overlay.initialized = true;
        return;
    }

    error = GetLastError();
    sg_nfc_card_overlay.shared = (struct card_overlay_ipc_shared *) MapViewOfFile(
        sg_nfc_card_overlay.mapping,
        FILE_MAP_ALL_ACCESS,
        0,
        0,
        sizeof(*sg_nfc_card_overlay.shared));

    if (sg_nfc_card_overlay.shared == NULL) {
        CloseHandle(sg_nfc_card_overlay.mapping);
        sg_nfc_card_overlay.mapping = NULL;
        sg_nfc_card_overlay.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(sg_nfc_card_overlay.shared, 0, sizeof(*sg_nfc_card_overlay.shared));
    }

    sg_nfc_card_overlay.initialized = true;
}

static void sg_nfc_card_overlay_get_key_path(char *path, size_t count)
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

static void sg_nfc_card_overlay_format_hex(
    const uint8_t *bytes,
    size_t nbytes,
    char *out,
    size_t out_count)
{
    size_t i;
    size_t pos;

    if (out == NULL || out_count == 0) {
        return;
    }

    out[0] = '\0';

    if (bytes == NULL) {
        return;
    }

    pos = 0;

    for (i = 0; i < nbytes && pos + 2 < out_count; i++) {
        int wrote;

        wrote = snprintf(out + pos, out_count - pos, "%02X", bytes[i]);

        if (wrote <= 0) {
            break;
        }

        pos += wrote;
    }

    out[out_count - 1] = '\0';
}

static void sg_nfc_card_overlay_publish_aime(const uint8_t *luid)
{
    char primary[CARD_OVERLAY_TEXT_LEN];

    sg_nfc_card_overlay_init();

    if (sg_nfc_card_overlay.shared == NULL) {
        return;
    }

    sg_nfc_card_overlay_format_hex(luid, ACCESS_CODE_SIZE, primary, sizeof(primary));
    sg_nfc_card_overlay.shared->active_type = CARD_OVERLAY_CARD_AIME;
    sg_nfc_card_overlay.shared->active_source =
        sg_nfc_card_overlay_resolve_source(CARD_OVERLAY_CARD_AIME);
    sg_nfc_card_overlay.shared->active_present = true;
    sg_nfc_card_overlay.shared->active_until = GetTickCount();
    strncpy(
        sg_nfc_card_overlay.shared->active_primary,
        primary,
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1);
    sg_nfc_card_overlay.shared->active_primary[
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1] = '\0';
    sg_nfc_card_overlay.shared->active_secondary[0] = '\0';
    strncpy(
        sg_nfc_card_overlay.shared->message,
        "Card detected via NFC backend",
        sizeof(sg_nfc_card_overlay.shared->message) - 1);
    sg_nfc_card_overlay.shared->message[
        sizeof(sg_nfc_card_overlay.shared->message) - 1] = '\0';
    sg_nfc_card_overlay_clear_felica_details();
    InterlockedIncrement(&sg_nfc_card_overlay.shared->status_seq);
}

static void sg_nfc_card_overlay_publish_mifare(const uint8_t *block, size_t nbytes)
{
    char primary[CARD_OVERLAY_TEXT_LEN];
    const uint8_t *display;
    size_t display_nbytes;

    sg_nfc_card_overlay_init();

    if (sg_nfc_card_overlay.shared == NULL) {
        return;
    }

    display = block;
    display_nbytes = nbytes;

    if (display_nbytes > ACCESS_CODE_SIZE) {
        display += display_nbytes - ACCESS_CODE_SIZE;
        display_nbytes = ACCESS_CODE_SIZE;
    }

    sg_nfc_card_overlay_format_hex(display, display_nbytes, primary, sizeof(primary));
    sg_nfc_card_overlay.shared->active_type = CARD_OVERLAY_CARD_MIFARE;
    sg_nfc_card_overlay.shared->active_source =
        sg_nfc_card_overlay_resolve_source(CARD_OVERLAY_CARD_MIFARE);
    sg_nfc_card_overlay.shared->active_present = true;
    sg_nfc_card_overlay.shared->active_until = GetTickCount();
    strncpy(
        sg_nfc_card_overlay.shared->active_primary,
        primary,
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1);
    sg_nfc_card_overlay.shared->active_primary[
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1] = '\0';
    sg_nfc_card_overlay.shared->active_secondary[0] = '\0';
    strncpy(
        sg_nfc_card_overlay.shared->message,
        "Card detected via NFC backend",
        sizeof(sg_nfc_card_overlay.shared->message) - 1);
    sg_nfc_card_overlay.shared->message[
        sizeof(sg_nfc_card_overlay.shared->message) - 1] = '\0';
    sg_nfc_card_overlay_clear_felica_details();
    InterlockedIncrement(&sg_nfc_card_overlay.shared->status_seq);
}

static void sg_nfc_card_overlay_clear_felica_details(void)
{
    sg_nfc_card_overlay.shared->felica_idm[0] = '\0';
    sg_nfc_card_overlay.shared->felica_pmm[0] = '\0';
    sg_nfc_card_overlay.shared->felica_minime_access_code[0] = '\0';
    sg_nfc_card_overlay.shared->felica_real_access_code[0] = '\0';
}

static void sg_nfc_card_overlay_publish_felica(uint64_t idm, uint64_t pmm)
{
    LONG source;
    char primary[CARD_OVERLAY_TEXT_LEN];
    char secondary[CARD_OVERLAY_TEXT_LEN];
    char idm_str[17];
    char pmm_str[17];
    char *minime_access;
    uint8_t idm_bytes[8];
    uint8_t pmm_bytes[8];
    struct seen_card *seen;
    size_t i;

    sg_nfc_card_overlay_init();

    if (sg_nfc_card_overlay.shared == NULL) {
        return;
    }

    for (i = 0; i < 8; i++) {
        idm_bytes[7 - i] = (uint8_t) (idm & 0xff);
        pmm_bytes[7 - i] = (uint8_t) (pmm & 0xff);
        idm >>= 8;
        pmm >>= 8;
    }

    snprintf(idm_str, sizeof(idm_str), "%02x%02x%02x%02x%02x%02x%02x%02x",
        idm_bytes[0], idm_bytes[1], idm_bytes[2], idm_bytes[3],
        idm_bytes[4], idm_bytes[5], idm_bytes[6], idm_bytes[7]);
    idm_str[sizeof(idm_str) - 1] = '\0';

    minime_access = minime_h2d(idm_str);
    seen = sg_nfc_find_seen_card(idm_str);
    source = sg_nfc_card_overlay_resolve_source(CARD_OVERLAY_CARD_FELICA);
    sg_nfc_card_overlay_format_hex(idm_bytes, sizeof(idm_bytes), primary, sizeof(primary));
    sg_nfc_card_overlay_format_hex(pmm_bytes, sizeof(pmm_bytes), secondary, sizeof(secondary));
    snprintf(pmm_str, sizeof(pmm_str), "%02x%02x%02x%02x%02x%02x%02x%02x",
        pmm_bytes[0], pmm_bytes[1], pmm_bytes[2], pmm_bytes[3],
        pmm_bytes[4], pmm_bytes[5], pmm_bytes[6], pmm_bytes[7]);
    pmm_str[sizeof(pmm_str) - 1] = '\0';

    sg_nfc_card_overlay.shared->active_type = CARD_OVERLAY_CARD_FELICA;
    sg_nfc_card_overlay.shared->active_source = source;
    sg_nfc_card_overlay.shared->active_present = true;
    sg_nfc_card_overlay.shared->active_until = GetTickCount();
    strncpy(
        sg_nfc_card_overlay.shared->active_primary,
        primary,
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1);
    sg_nfc_card_overlay.shared->active_primary[
        sizeof(sg_nfc_card_overlay.shared->active_primary) - 1] = '\0';
    strncpy(
        sg_nfc_card_overlay.shared->active_secondary,
        secondary,
        sizeof(sg_nfc_card_overlay.shared->active_secondary) - 1);
    sg_nfc_card_overlay.shared->active_secondary[
        sizeof(sg_nfc_card_overlay.shared->active_secondary) - 1] = '\0';
    sg_nfc_card_overlay.shared->message[0] = '\0';
    strncpy(
        sg_nfc_card_overlay.shared->felica_idm,
        idm_str,
        sizeof(sg_nfc_card_overlay.shared->felica_idm) - 1);
    sg_nfc_card_overlay.shared->felica_idm[
        sizeof(sg_nfc_card_overlay.shared->felica_idm) - 1] = '\0';
    strncpy(
        sg_nfc_card_overlay.shared->felica_pmm,
        pmm_str,
        sizeof(sg_nfc_card_overlay.shared->felica_pmm) - 1);
    sg_nfc_card_overlay.shared->felica_pmm[
        sizeof(sg_nfc_card_overlay.shared->felica_pmm) - 1] = '\0';
    if (minime_access != NULL) {
        strncpy(
            sg_nfc_card_overlay.shared->felica_minime_access_code,
            minime_access,
            sizeof(sg_nfc_card_overlay.shared->felica_minime_access_code) - 1);
        sg_nfc_card_overlay.shared->felica_minime_access_code[
            sizeof(sg_nfc_card_overlay.shared->felica_minime_access_code) - 1] = '\0';
        free(minime_access);
    } else {
        sg_nfc_card_overlay.shared->felica_minime_access_code[0] = '\0';
    }
    if (seen != NULL && seen->has_access_code) {
        strncpy(
            sg_nfc_card_overlay.shared->felica_real_access_code,
            seen->access_code,
            sizeof(sg_nfc_card_overlay.shared->felica_real_access_code) - 1);
        sg_nfc_card_overlay.shared->felica_real_access_code[
            sizeof(sg_nfc_card_overlay.shared->felica_real_access_code) - 1] = '\0';
    } else {
        sg_nfc_card_overlay.shared->felica_real_access_code[0] = '\0';
    }
    InterlockedIncrement(&sg_nfc_card_overlay.shared->status_seq);
}

static struct seen_card *sg_nfc_find_seen_card(const char *idm_str)
{
    size_t i;

    if (idm_str == NULL || idm_str[0] == '\0') {
        return NULL;
    }

    for (i = 0; i < seen_cards_count; i++) {
        if (strcmp(seen_cards[i].idm, idm_str) == 0) {
            return &seen_cards[i];
        }
    }

    return NULL;
}

static LONG sg_nfc_card_overlay_resolve_source(LONG card_type)
{
    LONG source;

    sg_nfc_card_overlay_init();

    if (sg_nfc_card_overlay.shared == NULL) {
        return CARD_OVERLAY_SOURCE_IO;
    }

    source = sg_nfc_card_overlay.shared->active_source;

    if (sg_nfc_card_overlay.shared->active_present
            && sg_nfc_card_overlay.shared->active_type == card_type
            && source != CARD_OVERLAY_SOURCE_NONE) {
        return source;
    }

    return CARD_OVERLAY_SOURCE_IO;
}

static unsigned __stdcall felica_lookup_thread(void *arg) {
    char access_code[21];

    (void) arg;
    access_code[0] = '\0';

    if (sg_nfc_felica_lookup_query(
            lookup_pending_idm,
            lookup_pending_pmm,
            access_code,
            sizeof(access_code)) &&
        strlen(access_code) == 20) {
        uint64_t idm = 0;
        uint64_t pmm = 0;

        /* Log-only: do NOT substitute the FeliCa card */
        snprintf(lookup_result_access_code,
                 sizeof(lookup_result_access_code),
                 "%s", access_code);
        dprintf("NFC: Real Access Code: %s\n",
                lookup_result_access_code);

        /* Update seen_cards cache */
        for (size_t i = 0; i < seen_cards_count; i++) {
            if (strcmp(seen_cards[i].idm, lookup_pending_idm) == 0) {
                snprintf(seen_cards[i].access_code,
                         sizeof(seen_cards[i].access_code),
                         "%s", lookup_result_access_code);
                seen_cards[i].has_access_code = true;
                break;
            }
        }

        if (sscanf(lookup_pending_idm, "%llx", &idm) == 1) {
            if (sscanf(lookup_pending_pmm, "%llx", &pmm) != 1) {
                pmm = (uint64_t) felica_get_generic_PMm();
            }

            sg_nfc_card_overlay_publish_felica(idm, pmm);
        }
    }

    lookup_active = false;
    return 0;
}

char *minime_h2d(const char *hex_str)
{
    unsigned long long dec;
    if (sscanf(hex_str, "%llx", &dec) != 1)
        return NULL;
    char *dec_str = malloc(21);
    if (!dec_str) return NULL;
    sprintf(dec_str, "%020llu", dec);
    return dec_str;
}

void sg_nfc_init(
    struct sg_nfc *nfc,
    uint8_t addr,
    const struct sg_nfc_ops *ops,
    void *ops_ctx,
    bool lookup_disabled)
{
    assert(nfc != NULL);
    assert(ops != NULL);

    nfc->ops = ops;
    nfc->ops_ctx = ops_ctx;
    nfc->addr = addr;
    nfc->lookup_disabled = lookup_disabled;
}

#ifdef NDEBUG
#define sg_nfc_dprintfv(nfc, fmt, ap)
#define sg_nfc_dprintf(nfc, fmt, ...)
#else
static void sg_nfc_dprintfv(
    const struct sg_nfc *nfc,
    const char *fmt,
    va_list ap)
{
    char body[256];
    char line[320];

    vsnprintf(body, sizeof(body), fmt, ap);
    snprintf(line, sizeof(line), "NFC %02x: %s", nfc->addr, body);
    dprintf("%s", line);
}

static void sg_nfc_dprintf(
    const struct sg_nfc *nfc,
    const char *fmt,
    ...)
{
    va_list ap;

    va_start(ap, fmt);
    sg_nfc_dprintfv(nfc, fmt, ap);
    va_end(ap);
}
#endif

void sg_nfc_transact(
    struct sg_nfc *nfc,
    struct iobuf *res_frame,
    const void *req_bytes,
    size_t req_nbytes)
{
    assert(nfc != NULL);
    assert(res_frame != NULL);
    assert(req_bytes != NULL);

    sg_req_transact(res_frame, req_bytes, req_nbytes, sg_nfc_dispatch, nfc);
}

static HRESULT sg_nfc_dispatch(
    void *ctx,
    const void *v_req,
    void *v_res)
{
    struct sg_nfc *nfc;
    const union sg_nfc_req_any *req;
    union sg_nfc_res_any *res;

    nfc = ctx;
    req = v_req;
    res = v_res;

    if (req->simple.hdr.addr != nfc->addr)
    {
        /* Not addressed to us, don't send a response */
        return S_FALSE;
    }

    switch (req->simple.hdr.cmd)
    {
    case SG_NFC_CMD_RESET:
        return sg_nfc_cmd_reset(nfc, &req->simple, &res->simple);

    case SG_NFC_CMD_GET_FW_VERSION:
        return sg_nfc_cmd_get_fw_version(
            nfc,
            &req->simple,
            &res->get_fw_version);

    case SG_NFC_CMD_GET_HW_VERSION:
        return sg_nfc_cmd_get_hw_version(
            nfc,
            &req->simple,
            &res->get_hw_version);

    case SG_NFC_CMD_POLL:
        return sg_nfc_cmd_poll(
            nfc,
            &req->simple,
            &res->poll);

    case SG_NFC_CMD_MIFARE_READ_BLOCK:
        return sg_nfc_cmd_mifare_read_block(
            nfc,
            &req->mifare_read_block,
            &res->mifare_read_block);

    case SG_NFC_CMD_FELICA_ENCAP:
        return sg_nfc_cmd_felica_encap(
            nfc,
            &req->felica_encap,
            &res->felica_encap);

    case SG_NFC_CMD_MIFARE_AUTHENTICATE:
    case SG_NFC_CMD_MIFARE_AUTHENTICATE_BANA:
    case SG_NFC_CMD_MIFARE_SELECT_TAG:
    case SG_NFC_CMD_MIFARE_SET_KEY_AIME:
    case SG_NFC_CMD_MIFARE_SET_KEY_BANA:
    case SG_NFC_CMD_RADIO_ON:
    case SG_NFC_CMD_RADIO_OFF:
    case SG_NFC_CMD_UNKNOW0:
    case SG_NFC_CMD_UNKNOW1:
        return sg_nfc_cmd_dummy(nfc, &req->simple, &res->simple);

    default:
        sg_nfc_dprintf(nfc, "Unimpl command %02x\n", req->simple.hdr.cmd);
        return sg_nfc_cmd_dummy(nfc, &req->simple, &res->simple);
        // return E_NOTIMPL;
    }
}

static HRESULT sg_nfc_cmd_reset(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_res_header *res)
{
    sg_nfc_dprintf(nfc, "Reset\n");

    /* Clear seen cards on reset */
    seen_cards_count = 0;
    last_lookup_idm[0] = '\0';
    lookup_active = false;
    sg_res_init(res, req, 0);
    res->status = 3;

    if (nfc->ops->reset) {
        nfc->ops->reset(nfc->ops_ctx);
    }

    return S_OK;
}

static HRESULT sg_nfc_cmd_get_fw_version(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_get_fw_version *res)
{
    uint8_t version;

    /* Dest version is not NUL terminated, this is intentional */
    sg_res_init(&res->res, req, 1);
    version = 0x94;

    if (nfc->ops->get_fw_version != NULL) {
        uint8_t candidate;
        HRESULT hr;

        hr = nfc->ops->get_fw_version(nfc->ops_ctx, &candidate, sizeof(candidate));

        if (SUCCEEDED(hr) && hr != S_FALSE) {
            version = candidate;
        }
    }

    memcpy(res->version, &version, sizeof(version));

    return S_OK;
}

static HRESULT sg_nfc_cmd_get_hw_version(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_get_hw_version *res)
{
    char version[sizeof(res->version)];

    /* Dest version is not NUL terminated, this is intentional */
    sg_res_init(&res->res, req, sizeof(res->version));
    memcpy(version, "837-15396", sizeof(res->version));

    if (nfc->ops->get_hw_version != NULL) {
        char candidate[sizeof(res->version)];
        HRESULT hr;

        memset(candidate, 0, sizeof(candidate));
        hr = nfc->ops->get_hw_version(nfc->ops_ctx, candidate, sizeof(candidate));

        if (SUCCEEDED(hr) && hr != S_FALSE) {
            memcpy(version, candidate, sizeof(version));
        }
    }

    memcpy(res->version, version, sizeof(res->version));

    return S_OK;
}

static HRESULT sg_nfc_cmd_poll(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_nfc_res_poll *res)
{
    struct sg_nfc_poll_mifare mifare;
    struct sg_nfc_poll_felica felica;
    HRESULT hr;

    hr = nfc->ops->poll(nfc->ops_ctx);

    if (FAILED(hr))
    {
        return hr;
    }

    hr = sg_nfc_poll_felica(nfc, &felica);

    if (SUCCEEDED(hr) && hr != S_FALSE)
    {
        sg_res_init(&res->res, req, 1 + sizeof(felica));
        memcpy(res->payload, &felica, sizeof(felica));
        res->count = 1;

        return S_OK;
    }

    hr = sg_nfc_poll_mifare(nfc, &mifare);

    if (SUCCEEDED(hr) && hr != S_FALSE)
    {
        sg_res_init(&res->res, req, 1 + sizeof(mifare));
        memcpy(res->payload, &mifare, sizeof(mifare));
        res->count = 1;

        return S_OK;
    }

    hr = sg_nfc_poll_aime(nfc, &mifare);

    if (SUCCEEDED(hr) && hr != S_FALSE)
    {
        sg_res_init(&res->res, req, 1 + sizeof(mifare));
        memcpy(res->payload, &mifare, sizeof(mifare));
        res->count = 1;

        return S_OK;
    }

    sg_res_init(&res->res, req, 1);
    res->count = 0;

    return S_OK;
}

static HRESULT sg_nfc_poll_aime(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_mifare *mifare)
{
    uint8_t luid[10];
    HRESULT hr;

    /* Call backend */

    if (nfc->ops->get_aime_id != NULL)
    {
        hr = nfc->ops->get_aime_id(nfc->ops_ctx, luid, sizeof(luid));
    }
    else
    {
        hr = S_FALSE;
    }

    if (FAILED(hr) || hr == S_FALSE)
    {
        return hr;
    }

    sg_nfc_dprintf(nfc, "AiMe card is present\n");

    /* Construct response (use an arbitrary UID) */

    mifare->type = 0x10;
    mifare->id_len = sizeof(mifare->uid);
    mifare->uid = _byteswap_ulong(0x01020304);

    /* Initialize MIFARE IC emulator */

    dprintf("NFC: Old Type Aime Card Detected\n");
    // Access code printout is wrong; revisit before enabling it.
    //dprintf("NFC: Access Code: %llu\n", (unsigned long long)*luid);
    sg_nfc_card_overlay_publish_aime(luid);

    hr = aime_card_populate(&nfc->mifare, luid, sizeof(luid));

    if (FAILED(hr))
    {
        return hr;
    }

    return S_OK;
}

static HRESULT sg_nfc_poll_mifare(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_mifare *mifare)
{
    uint8_t block[32];
    HRESULT hr;

    /* Call backend */

    if (nfc->ops->get_mifare_block != NULL)
    {
        hr = nfc->ops->get_mifare_block(nfc->ops_ctx, block, sizeof(block));
    }
    else
    {
        hr = S_FALSE;
    }

    if (FAILED(hr) || hr == S_FALSE)
    {
        return hr;
    }

    sg_nfc_dprintf(nfc, "Mifare card is present\n");

    /* Construct response (use an arbitrary UID) */

    mifare->type = 0x10;
    mifare->id_len = sizeof(mifare->uid);
    mifare->uid = _byteswap_ulong(0x01020304);

    /* Initialize MIFARE IC emulator */
    memset(&nfc->mifare, 0, sizeof(nfc->mifare));
    memcpy(&nfc->mifare.sectors[0].blocks[1], block, sizeof(block));
    sg_nfc_card_overlay_publish_mifare(block, sizeof(block));

    if (FAILED(hr))
    {
        return hr;
    }

    return S_OK;
}

static HRESULT sg_nfc_poll_felica(
    struct sg_nfc *nfc,
    struct sg_nfc_poll_felica *felica)
{
    HRESULT hr = S_FALSE;
    uint64_t idm = 0;
    uint64_t pmm = 0;
    bool has_real_pmm = false;

    /* Call backend */
    if (nfc->ops->get_felica_id != NULL)
    {
        hr = nfc->ops->get_felica_id(nfc->ops_ctx, &idm);
    }

    if (FAILED(hr) || hr == S_FALSE)
    {
        return hr;
    }

    /* Try to get real PMm from reader */
    if (nfc->ops->get_felica_pmm != NULL) {
        hr = nfc->ops->get_felica_pmm(nfc->ops_ctx, &pmm);
        if (hr == S_OK) {
            has_real_pmm = true;
        }
    }

    /* Trigger lookup:
       - Always if real PMm was provided by reader
       - Otherwise only if IDm starts with 012e (generated FeliCa prefix) */
    if (!nfc->lookup_disabled && sg_nfc_felica_lookup_supported()) {
        char cur_idm_str[17];
        sprintf(cur_idm_str, "%016llx", (unsigned long long)idm);
        uint8_t b0 = (uint8_t)((idm >> 56) & 0xFF);
        uint8_t b1 = (uint8_t)((idm >> 48) & 0xFF);


        /* If a different card arrived, cancel any stale lookup_active guard */
        if (lookup_active && strcmp(cur_idm_str, last_lookup_idm) != 0) {
            lookup_active = false;
        }

        struct seen_card *cur_sc = NULL;
        for (size_t i = 0; i < seen_cards_count; i++) {
            if (strcmp(seen_cards[i].idm, cur_idm_str) == 0) {
                cur_sc = &seen_cards[i];
                break;
            }
        }

        if (cur_sc == NULL && !lookup_active) {
            bool do_lookup = has_real_pmm || (b0 == 0x01 && b1 == 0x2e) || (b0 == 0x01 && b1 == 0x40) || (b0 == 0x01 && b1 == 0x12);
            if (do_lookup) {
                lookup_active = true;
                memcpy(last_lookup_idm, cur_idm_str, sizeof(last_lookup_idm));

                /* Add to seen cards */
                if (seen_cards_count < _countof(seen_cards)) {
                    snprintf(seen_cards[seen_cards_count].idm, sizeof(seen_cards[seen_cards_count].idm), "%s", cur_idm_str);
                    seen_cards[seen_cards_count].has_access_code = false;
                    seen_cards_count++;
                }

                snprintf(lookup_pending_idm, sizeof(lookup_pending_idm), "%s", cur_idm_str);
                snprintf(lookup_pending_pmm, sizeof(lookup_pending_pmm), "%016llx", (unsigned long long)pmm);
                {
                    uintptr_t th = _beginthreadex(NULL, 0, felica_lookup_thread, NULL, 0, NULL);
                    if (th != 0) {
                        CloseHandle((HANDLE) th);
                    } else {
                        lookup_active = false;
                    }
                }
            }
        }
    }

    if (!has_real_pmm) {
        pmm = felica_get_generic_PMm();
    }

    sg_nfc_dprintf(nfc, "FeliCa card is present\n");

    /* Construct poll response; keep original type 0x20 */
    felica->type = 0x20;
    felica->id_len = sizeof(felica->IDm) + sizeof(felica->PMm);
    felica->IDm = _byteswap_uint64(idm);
    felica->PMm = _byteswap_uint64(pmm);

    /* Initialize FeliCa IC emulator */
    nfc->felica.IDm = idm;
    nfc->felica.PMm = pmm;
    nfc->felica.system_code = 0x88b4;

    /* Log information */
    char idm_str[17];
    snprintf(idm_str, sizeof(idm_str), "%016llx", (unsigned long long)idm);
    const char *ac_str = minime_h2d(idm_str);
    dprintf("NFC: FeliCa card detected (IDm: %s)\n", idm_str);
    if (ac_str) {
        dprintf("NFC: FeliCa card detected (Minime Access Code: %s)\n", ac_str);
        free((void*)ac_str);
    }
    sg_nfc_card_overlay_publish_felica(idm, pmm);
    return S_OK;
}

static HRESULT sg_nfc_cmd_mifare_read_block(
    struct sg_nfc *nfc,
    const struct sg_nfc_req_mifare_read_block *req,
    struct sg_nfc_res_mifare_read_block *res)
{
    uint32_t uid;

    if (req->req.payload_len != sizeof(req->payload))
    {
        sg_nfc_dprintf(nfc, "%s: Payload size is incorrect\n", __func__);

        return E_FAIL;
    }

    uid = _byteswap_ulong(req->payload.uid);

    sg_nfc_dprintf(nfc, "Read uid %08x block %i\n", uid, req->payload.block_no);

    if (req->payload.block_no > 3)
    {
        sg_nfc_dprintf(nfc, "MIFARE block number out of range\n");

        return E_FAIL;
    }

    sg_res_init(&res->res, &req->req, sizeof(res->block));

    memcpy(res->block,
           nfc->mifare.sectors[0].blocks[req->payload.block_no].bytes,
           sizeof(res->block));

    return S_OK;
}

static HRESULT sg_nfc_cmd_felica_encap(
    struct sg_nfc *nfc,
    const struct sg_nfc_req_felica_encap *req,
    struct sg_nfc_res_felica_encap *res)
{
    struct const_iobuf f_req;
    struct iobuf f_res;
    HRESULT hr;

    /* First byte of encapsulated request and response is a length byte
       (inclusive of itself). The FeliCa emulator expects its caller to handle
       that length byte on its behalf (we adopt the convention that the length
       byte is part of the FeliCa protocol's framing layer). */

    if (req->req.payload_len != 8 + req->payload[0])
    {
        sg_nfc_dprintf(
            nfc,
            "FeliCa encap payload length mismatch: sg %i != felica %i + 8",
            req->req.payload_len,
            req->payload[0]);

        return E_FAIL;
    }

    f_req.bytes = req->payload;
    f_req.nbytes = req->payload[0];
    f_req.pos = 1;

    f_res.bytes = res->payload;
    f_res.nbytes = sizeof(res->payload);
    f_res.pos = 1;

#if 0
    dprintf("FELICA OUTBOUND:\n");
    dump_const_iobuf(&f_req);
#endif

    hr = felica_transact(&nfc->felica, &f_req, &f_res);

    if (FAILED(hr))
    {
        return hr;
    }

    sg_res_init(&res->res, &req->req, f_res.pos);
    res->payload[0] = f_res.pos;

#if 0
    dprintf("FELICA INBOUND:\n");
    dump_iobuf(&f_res);
#endif

    return S_OK;
}

static HRESULT sg_nfc_cmd_dummy(
    struct sg_nfc *nfc,
    const struct sg_req_header *req,
    struct sg_res_header *res)
{
    sg_res_init(res, req, 0);

    return S_OK;
}
