#pragma once

#include <windows.h>

#include <stddef.h>
#include <stdint.h>

#include "hook/iobuf.h"

#include "iccard/felica.h"
#include "iccard/mifare.h"

struct sg_nfc_ops {
    HRESULT (*poll)(void *ctx);
    HRESULT (*get_aime_id)(void *ctx, uint8_t *luid, size_t nbytes);
    HRESULT (*get_mifare_block)(void *ctx, uint8_t *block, size_t nbytes);
    HRESULT (*get_felica_id)(void *ctx, uint64_t *IDm);
    HRESULT (*get_felica_pmm)(void *ctx, uint64_t *PMm);
    HRESULT (*get_fw_version)(void *ctx, uint8_t *version, size_t nbytes);
    HRESULT (*get_hw_version)(void *ctx, char *version, size_t nbytes);
    HRESULT (*reset)(void *ctx);
};

struct sg_nfc {
    const struct sg_nfc_ops *ops;
    void *ops_ctx;
    uint8_t addr;
    struct felica felica;
    struct mifare mifare;
    bool lookup_disabled;
};


void sg_nfc_init(
        struct sg_nfc *nfc,
        uint8_t addr,
        const struct sg_nfc_ops *ops,
        void *ops_ctx,
        bool lookup_disabled);


void sg_nfc_transact(
        struct sg_nfc *nfc,
        struct iobuf *res_frame,
        const void *req_bytes,
        size_t req_nbytes);


char *minime_h2d(const char *hex_str);
