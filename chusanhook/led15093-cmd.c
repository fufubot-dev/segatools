#include <assert.h>

#include "chusanhook/led15093-cmd.h"
#include "chusanhook/led15093-frame.h"

#include "hook/iobuf.h"

#include "util/dprintf.h"

union led15093_req_any
{
    struct led15093_req_header req;
    uint8_t bytes[256];
};

union led15093_res_any
{
    struct led15093_res_header res;
    uint8_t bytes[256];
};

static HRESULT led15093_req_validate(const void *ptr, size_t nbytes);

static void led15093_res_error(
    struct led15093_res_header *res,
    const struct led15093_req_header *req);

static HRESULT led15093_req_validate(const void *ptr, size_t nbytes)
{
    const struct led15093_req_header *req;
    size_t payload_len;

    assert(ptr != NULL);

    if (nbytes < sizeof(*req))
    {
        dprintf("LED15093 Cmd: Request header truncated\n");

        return E_FAIL;
    }

    req = ptr;

    /*
    if (req->hdr.frame_len != nbytes) {
        dprintf("LED15093 Cmd: Frame length mismatch: got %i exp %i\n",
                req->hdr.frame_len,
                (int) nbytes);

        return E_FAIL;
    }
    */

    payload_len = nbytes - sizeof(req->hdr);

    if (req->hdr.payload_len != payload_len)
    {
        dprintf("LED15093 Cmd: Payload length mismatch: got %i exp %i\n",
                req->hdr.payload_len,
                (int)payload_len);

        return E_FAIL;
    }

    return S_OK;
}

void led15093_req_transact(
    struct iobuf *res_frame,
    const uint8_t *req_bytes,
    size_t req_nbytes,
    led15093_dispatch_fn_t dispatch,
    void *ctx)
{
    struct iobuf req_span;
    union led15093_req_any req;
    union led15093_res_any res;
    HRESULT hr;

    assert(res_frame != NULL);
    assert(req_bytes != NULL);
    assert(dispatch != NULL);

    req_span.bytes = req.bytes;
    req_span.nbytes = sizeof(req.bytes);
    req_span.pos = 0;

    hr = led15093_frame_decode(&req_span, req_bytes, req_nbytes);

    if (FAILED(hr))
    {
        return;
    }

    hr = led15093_req_validate(req.bytes, req_span.pos);

    if (FAILED(hr))
    {
        return;
    }

    hr = dispatch(ctx, &req, &res);

    if (hr != S_FALSE)
    {
        if (FAILED(hr))
        {
            led15093_res_error(&res.res, &req.req);
        }

        led15093_frame_encode(res_frame, res.bytes, res.res.hdr.payload_len + sizeof(res.res.hdr));
    }
}

void led15093_res_init(
    struct led15093_res_header *res,
    const struct led15093_req_header *req,
    size_t payload_len)
{
    assert(res != NULL);
    assert(req != NULL);

    // res->hdr.frame_len = sizeof(*res) + payload_len;
    res->hdr.dst = req->hdr.src;
    res->hdr.src = req->hdr.dst;
    res->hdr.payload_len = payload_len;
    res->cmd = req->cmd;
    res->status = 1;
    res->report = 1;
}

static void led15093_res_error(
    struct led15093_res_header *res,
    const struct led15093_req_header *req)
{
    assert(res != NULL);
    assert(req != NULL);

    // res->hdr.frame_len = sizeof(*res);
    res->hdr.dst = req->hdr.src;
    res->hdr.src = req->hdr.dst;
    res->cmd = req->cmd;
    res->status = 0;
    res->report = 1;
    res->hdr.payload_len = 0;
}
