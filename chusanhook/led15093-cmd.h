#pragma once

#include <windows.h>

#include <stddef.h>
#include <stdint.h>

#include "hook/iobuf.h"

struct led15093_header {
    uint8_t dst;
    uint8_t src;
    uint8_t payload_len;
};

struct led15093_req_header {
    struct led15093_header hdr;
    uint8_t cmd;
};

struct led15093_res_header {
    struct led15093_header hdr;
    uint8_t status;
    uint8_t cmd;
    uint8_t report;
};

typedef HRESULT (*led15093_dispatch_fn_t)(
        void *ctx,
        const void *req,
        void *res);

void led15093_req_transact(
        struct iobuf *res_frame,
        const uint8_t *req_bytes,
        size_t req_nbytes,
        led15093_dispatch_fn_t dispatch,
        void *ctx);

void led15093_res_init(
        struct led15093_res_header *res,
        const struct led15093_req_header *req,
        size_t payload_len);
