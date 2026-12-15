#include <windows.h>
#include <d3d9.h>

#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "gfxhook/d3d9-screenresize.h"
#include "overlay/overlay-panel.h"

#include "util/dprintf.h"

struct gfx_d3d9_screen_resize {
    IDirect3DDevice9 *device;
    IDirect3DTexture9 *surface_tex;
    IDirect3DSurface9 *surface;
    UINT surface_width;
    UINT surface_height;
    D3DFORMAT surface_format;
};

static struct gfx_d3d9_screen_resize *gfx_d3d9_screen_resize_active;
static struct gfx_screen_resize_status gfx_d3d9_screen_resize_status;
static bool gfx_d3d9_screen_resize_status_valid;

static bool gfx_d3d9_screen_resize_get_client_size(
        struct gfx_d3d9_screen_resize *resize,
        UINT *width,
        UINT *height);
static void gfx_d3d9_screen_resize_get_present_size(
        struct gfx_d3d9_screen_resize *resize,
        UINT backbuffer_width,
        UINT backbuffer_height,
        UINT *present_width,
        UINT *present_height);
static void gfx_d3d9_screen_resize_invalidate_status(void);
static void gfx_d3d9_screen_resize_update_status(
        const D3DSURFACE_DESC *desc,
        const D3DVIEWPORT9 *viewport,
        UINT present_width,
        UINT present_height,
        const RECT *virtual_dest_rect,
        bool use_custom_resize);

static void gfx_d3d9_screen_resize_invalidate_status(void)
{
    memset(&gfx_d3d9_screen_resize_status, 0, sizeof(gfx_d3d9_screen_resize_status));
    gfx_d3d9_screen_resize_status_valid = false;
    gfx_screen_resize_publish_runtime_status(NULL, false);
}

void gfx_d3d9_screen_resize_invalidate_runtime(void)
{
    gfx_d3d9_screen_resize_invalidate_status();
}

static void gfx_d3d9_screen_resize_update_status(
        const D3DSURFACE_DESC *desc,
        const D3DVIEWPORT9 *viewport,
        UINT present_width,
        UINT present_height,
        const RECT *virtual_dest_rect,
        bool use_custom_resize)
{
    struct gfx_screen_resize_status *status;

    if (gfx_d3d9_screen_resize_active == NULL
            || desc == NULL
            || viewport == NULL
            || virtual_dest_rect == NULL) {
        gfx_d3d9_screen_resize_invalidate_status();
        return;
    }

    status = &gfx_d3d9_screen_resize_status;
    memset(status, 0, sizeof(*status));

    status->backbuffer_width = (int) desc->Width;
    status->backbuffer_height = (int) desc->Height;
    status->display_width = (int) present_width;
    status->display_height = (int) present_height;
    status->content_left = virtual_dest_rect->left;
    status->content_top = virtual_dest_rect->top;
    status->content_width = virtual_dest_rect->right - virtual_dest_rect->left;
    status->content_height = virtual_dest_rect->bottom - virtual_dest_rect->top;
    status->auto_fit_active = !use_custom_resize
            && (viewport->X != 0
                || viewport->Y != 0
                || viewport->Width != desc->Width
                || viewport->Height != desc->Height);

    gfx_d3d9_screen_resize_status_valid = true;
    gfx_screen_resize_publish_runtime_status(status, true);
}

static void gfx_d3d9_screen_resize_dispose_resources(
        struct gfx_d3d9_screen_resize *resize)
{
    if (resize->surface != NULL) {
        IDirect3DSurface9_Release(resize->surface);
        resize->surface = NULL;
    }

    if (resize->surface_tex != NULL) {
        IDirect3DTexture9_Release(resize->surface_tex);
        resize->surface_tex = NULL;
    }

    resize->surface_width = 0;
    resize->surface_height = 0;
    resize->surface_format = D3DFMT_UNKNOWN;
}

static float gfx_d3d9_screen_resize_clamp_scale(float scale)
{
    if (scale < (1.0f / 3.0f)) {
        return 1.0f / 3.0f;
    }

    if (scale > 8.0f) {
        return 8.0f;
    }

    return scale;
}

static long gfx_d3d9_screen_resize_clamp_long(long value, long min, long max)
{
    if (value < min) {
        return min;
    }

    if (value > max) {
        return max;
    }

    return value;
}

static void gfx_d3d9_screen_resize_get_present_size(
        struct gfx_d3d9_screen_resize *resize,
        UINT backbuffer_width,
        UINT backbuffer_height,
        UINT *present_width,
        UINT *present_height)
{
    assert(resize != NULL);
    assert(present_width != NULL);
    assert(present_height != NULL);

    *present_width = backbuffer_width;
    *present_height = backbuffer_height;

    if (gfx_d3d9_screen_resize_get_client_size(
                resize,
                present_width,
                present_height)
            && *present_width > 0
            && *present_height > 0) {
        return;
    }

    *present_width = backbuffer_width;
    *present_height = backbuffer_height;
}

static void gfx_d3d9_screen_resize_fill_bars(
        IDirect3DDevice9 *device,
        const D3DSURFACE_DESC *desc,
        const RECT *dest_rect)
{
    D3DRECT rects[4];
    DWORD rect_count;

    assert(device != NULL);
    assert(desc != NULL);
    assert(dest_rect != NULL);

    rect_count = 0;

    if (dest_rect->top > 0) {
        rects[rect_count].x1 = 0;
        rects[rect_count].y1 = 0;
        rects[rect_count].x2 = desc->Width;
        rects[rect_count].y2 = dest_rect->top;
        rect_count++;
    }

    if (dest_rect->bottom < (LONG) desc->Height) {
        rects[rect_count].x1 = 0;
        rects[rect_count].y1 = dest_rect->bottom;
        rects[rect_count].x2 = desc->Width;
        rects[rect_count].y2 = desc->Height;
        rect_count++;
    }

    if (dest_rect->left > 0) {
        rects[rect_count].x1 = 0;
        rects[rect_count].y1 = dest_rect->top;
        rects[rect_count].x2 = dest_rect->left;
        rects[rect_count].y2 = dest_rect->bottom;
        rect_count++;
    }

    if (dest_rect->right < (LONG) desc->Width) {
        rects[rect_count].x1 = dest_rect->right;
        rects[rect_count].y1 = dest_rect->top;
        rects[rect_count].x2 = desc->Width;
        rects[rect_count].y2 = dest_rect->bottom;
        rect_count++;
    }

    if (rect_count > 0) {
        IDirect3DDevice9_Clear(
                device,
                rect_count,
                rects,
                D3DCLEAR_TARGET,
                D3DCOLOR_XRGB(0, 0, 0),
                1.0f,
                0);
    }
}

static bool gfx_d3d9_screen_resize_get_client_size(
        struct gfx_d3d9_screen_resize *resize,
        UINT *width,
        UINT *height)
{
    D3DDEVICE_CREATION_PARAMETERS params;
    RECT rect;

    assert(resize != NULL);
    assert(width != NULL);
    assert(height != NULL);

    *width = 0;
    *height = 0;

    if (!gfx_config.windowed || !gfx_config.framed || gfx_config.borderless_windowed) {
        return false;
    }

    memset(&params, 0, sizeof(params));

    if (FAILED(IDirect3DDevice9_GetCreationParameters(resize->device, &params))
            || params.hFocusWindow == NULL
            || !GetClientRect(params.hFocusWindow, &rect)
            || rect.right <= rect.left
            || rect.bottom <= rect.top) {
        return false;
    }

    *width = (UINT) (rect.right - rect.left);
    *height = (UINT) (rect.bottom - rect.top);

    return true;
}

static void gfx_d3d9_screen_resize_map_rect(
        const RECT *source_rect,
        UINT source_width,
        UINT source_height,
        UINT target_width,
        UINT target_height,
        RECT *target_rect)
{
    assert(source_rect != NULL);
    assert(target_rect != NULL);

    if (source_width == 0 || source_height == 0 || target_width == 0 || target_height == 0) {
        memset(target_rect, 0, sizeof(*target_rect));
        return;
    }

    target_rect->left = (LONG) (((LONGLONG) source_rect->left * target_width) / source_width);
    target_rect->top = (LONG) (((LONGLONG) source_rect->top * target_height) / source_height);
    target_rect->right = (LONG) (((LONGLONG) source_rect->right * target_width) / source_width);
    target_rect->bottom = (LONG) (((LONGLONG) source_rect->bottom * target_height) / source_height);
}

static void gfx_d3d9_screen_resize_compute_virtual_dest_rect(
        UINT content_width,
        UINT content_height,
        UINT present_width,
        UINT present_height,
        RECT *virtual_dest_rect)
{
    float source_aspect;
    float dest_aspect;
    long dest_width;
    long dest_height;

    assert(virtual_dest_rect != NULL);

    if (content_width == 0 || content_height == 0 || present_width == 0 || present_height == 0) {
        memset(virtual_dest_rect, 0, sizeof(*virtual_dest_rect));
        return;
    }

    source_aspect = (float) content_width / (float) content_height;
    dest_aspect = (float) present_width / (float) present_height;

    if (source_aspect > dest_aspect) {
        dest_width = (long) present_width;
        dest_height = (long) ((float) dest_width / source_aspect);
    } else {
        dest_height = (long) present_height;
        dest_width = (long) ((float) dest_height * source_aspect);
    }

    virtual_dest_rect->left = ((LONG) present_width - dest_width) / 2;
    virtual_dest_rect->top = ((LONG) present_height - dest_height) / 2;
    virtual_dest_rect->right = virtual_dest_rect->left + dest_width;
    virtual_dest_rect->bottom = virtual_dest_rect->top + dest_height;
}

static HRESULT gfx_d3d9_screen_resize_ensure_resources(
        struct gfx_d3d9_screen_resize *resize,
        const D3DSURFACE_DESC *desc)
{
    D3DCAPS9 caps;
    HRESULT hr;
    UINT width;
    UINT height;

    assert(resize != NULL);
    assert(desc != NULL);

    /*
     * 开启screenresize需要3倍的surface大小才能缩小（ ui里最多给缩小到0.33倍）
     * 不开启的话，即使是窗口化resize也不需要更大的surface大小，因为他只是放大到窗口的大小而已
     */
    if (gfx_config.screenresize.enable) {
        width = desc->Width * 3;
        height = desc->Height * 3;
    } else {
        width = desc->Width;
        height = desc->Height;
    }

    memset(&caps, 0, sizeof(caps));

    if (SUCCEEDED(IDirect3DDevice9_GetDeviceCaps(resize->device, &caps))) {
        if (caps.MaxTextureWidth > 0 && width > caps.MaxTextureWidth) {
            dprintf(
                    "Gfx D3D9 ScreenResize: clamping surface width from %u to %lu\n",
                    width,
                    caps.MaxTextureWidth);
            width = caps.MaxTextureWidth;
        }

        if (caps.MaxTextureHeight > 0 && height > caps.MaxTextureHeight) {
            dprintf(
                    "Gfx D3D9 ScreenResize: clamping surface height from %u to %lu\n",
                    height,
                    caps.MaxTextureHeight);
            height = caps.MaxTextureHeight;
        }
    }

    if (resize->surface != NULL
            && resize->surface_width == width
            && resize->surface_height == height
            && resize->surface_format == desc->Format) {
        return S_OK;
    }

    gfx_d3d9_screen_resize_dispose_resources(resize);

    hr = IDirect3DDevice9_CreateTexture(
            resize->device,
            width,
            height,
            1,
            D3DUSAGE_RENDERTARGET,
            desc->Format,
            D3DPOOL_DEFAULT,
            &resize->surface_tex,
            NULL);

    if (FAILED(hr)) {
        dprintf("Gfx D3D9 ScreenResize: CreateTexture failed: %lx\n", hr);
        return hr;
    }

    hr = IDirect3DTexture9_GetSurfaceLevel(resize->surface_tex, 0, &resize->surface);

    if (FAILED(hr)) {
        dprintf("Gfx D3D9 ScreenResize: GetSurfaceLevel failed: %lx\n", hr);
        gfx_d3d9_screen_resize_dispose_resources(resize);
        return hr;
    }

    resize->surface_width = width;
    resize->surface_height = height;
    resize->surface_format = desc->Format;

    return S_OK;
}

HRESULT gfx_d3d9_screen_resize_create(
        struct gfx_d3d9_screen_resize **resize,
        IDirect3DDevice9 *device)
{
    struct gfx_d3d9_screen_resize *state;

    assert(resize != NULL);
    assert(device != NULL);

    state = malloc(sizeof(*state));

    if (state == NULL) {
        return E_OUTOFMEMORY;
    }

    memset(state, 0, sizeof(*state));
    state->device = device;
    gfx_d3d9_screen_resize_invalidate_status();

    if (gfx_d3d9_screen_resize_active != NULL) {
        dprintf("Gfx D3D9 ScreenResize: replacing previous active state\n");
        gfx_d3d9_screen_resize_dispose_resources(gfx_d3d9_screen_resize_active);
        free(gfx_d3d9_screen_resize_active);
    }

    if (gfx_config.screenresize.enable) {
        dprintf("Gfx D3D9 ScreenResize: enabled\n");
    }

    gfx_d3d9_screen_resize_active = state;

    *resize = state;

    return S_OK;
}

void gfx_d3d9_screen_resize_on_reset(struct gfx_d3d9_screen_resize *resize)
{
    if (resize == NULL) {
        return;
    }

    gfx_d3d9_screen_resize_invalidate_status();
    gfx_d3d9_screen_resize_dispose_resources(resize);
}

void gfx_d3d9_screen_resize_on_reset_complete(
        struct gfx_d3d9_screen_resize *resize,
        HRESULT hr)
{
    if (resize == NULL) {
        return;
    }

    if (SUCCEEDED(hr)) {
        gfx_d3d9_screen_resize_invalidate_status();
        dprintf("Gfx D3D9 ScreenResize: reset complete\n");
    }
}

/**
 * 缩放绘制
 */
void gfx_d3d9_screen_resize_end_scene(struct gfx_d3d9_screen_resize *resize)
{
    IDirect3DSurface9 *target;
    D3DSURFACE_DESC desc;
    D3DVIEWPORT9 viewport;
    RECT content_rect;
    RECT origin_rect;
    RECT source_rect;
    RECT dest_rect;
    long src_width;
    long src_height;
    long center_x;
    long center_y;
    long max_left;
    long max_top;
    UINT present_width;
    UINT present_height;
    RECT virtual_dest_rect;
    float scale_x;
    float scale_y;
    D3DTEXTUREFILTERTYPE filter;
    bool use_custom_resize;
    HRESULT hr;

    if (resize == NULL) {
        return;
    }

    /*
     * The game renders into the current viewport first. We then copy that
     * region into an intermediate surface and stretch it back into the final
     * presentation rect. Keeping this in EndScene avoids forcing extra Reset
     * calls while still letting overlay render later in Present.
     */

    target = NULL;

    hr = IDirect3DDevice9_GetRenderTarget(resize->device, 0, &target);

    if (FAILED(hr) || target == NULL) {
        goto end;
    }

    hr = IDirect3DSurface9_GetDesc(target, &desc);

    if (FAILED(hr)) {
        goto end;
    }

    gfx_d3d9_screen_resize_get_present_size(
            resize,
            desc.Width,
            desc.Height,
            &present_width,
            &present_height);

    memset(&viewport, 0, sizeof(viewport));

    // 获取viewport，失败就按照全屏处理
    hr = IDirect3DDevice9_GetViewport(resize->device, &viewport);

    if (FAILED(hr) || viewport.Width == 0 || viewport.Height == 0) {
        viewport.X = 0;
        viewport.Y = 0;
        viewport.Width = desc.Width;
        viewport.Height = desc.Height;
    }

    if (viewport.X >= desc.Width || viewport.Y >= desc.Height) {
        goto end;
    }

    if (viewport.X + viewport.Width > desc.Width) {
        viewport.Width = desc.Width - viewport.X;
    }

    if (viewport.Y + viewport.Height > desc.Height) {
        viewport.Height = desc.Height - viewport.Y;
    }

    // 计算rect
    content_rect.left = (LONG) viewport.X;
    content_rect.top = (LONG) viewport.Y;
    content_rect.right = content_rect.left + (LONG) viewport.Width;
    content_rect.bottom = content_rect.top + (LONG) viewport.Height;

    use_custom_resize = gfx_config.screenresize.enable;

    /*
     * 性能优先：只有真正进入 screenresize pass 的帧才刷新运行时状态缓存。
     * 如果这一帧根本不需要 pass，就不额外查询/维护这些调试数据。
     */
    if (!use_custom_resize
            && content_rect.left == 0
            && content_rect.top == 0
            && (UINT) (content_rect.right - content_rect.left) == desc.Width
            && (UINT) (content_rect.bottom - content_rect.top) == desc.Height) {
        gfx_d3d9_screen_resize_invalidate_status();
        goto end;
    }

    hr = gfx_d3d9_screen_resize_ensure_resources(resize, &desc);

    if (FAILED(hr) || resize->surface == NULL) {
        goto end;
    }

    origin_rect.left = ((LONG) resize->surface_width - (LONG) viewport.Width) / 2;
    origin_rect.top = ((LONG) resize->surface_height - (LONG) viewport.Height) / 2;
    origin_rect.right = origin_rect.left + (LONG) viewport.Width;
    origin_rect.bottom = origin_rect.top + (LONG) viewport.Height;

    hr = IDirect3DDevice9_StretchRect(
            resize->device,
            target,
            &content_rect,
            resize->surface,
            &origin_rect,
            D3DTEXF_NONE);

    if (FAILED(hr)) {
        goto end;
    }

    if (use_custom_resize) {
        scale_x = gfx_d3d9_screen_resize_clamp_scale(gfx_config.screenresize.scale_x);
        scale_y = gfx_d3d9_screen_resize_clamp_scale(gfx_config.screenresize.scale_y);
    } else {
        scale_x = 1.0f;
        scale_y = 1.0f;
    }

    src_width = (long) ((float) viewport.Width / scale_x);
    src_height = (long) ((float) viewport.Height / scale_y);

    if (use_custom_resize && gfx_config.screenresize.keep_aspect_ratio) {
        float aspect;
        float requested_aspect;

        aspect = (float) viewport.Width / (float) viewport.Height;
        requested_aspect = (float) src_width / (float) src_height;

        if (requested_aspect > aspect) {
            src_width = (long) ((float) src_height * aspect);
        } else {
            src_height = (long) ((float) src_width / aspect);
        }
    }

    src_width = gfx_d3d9_screen_resize_clamp_long(
            src_width,
            1,
            (long) resize->surface_width);
    src_height = gfx_d3d9_screen_resize_clamp_long(
            src_height,
            1,
            (long) resize->surface_height);

    center_x = (long) resize->surface_width / 2;
    center_y = (long) resize->surface_height / 2;

    if (use_custom_resize) {
        center_x -= gfx_config.screenresize.offset_x;
        center_y -= gfx_config.screenresize.offset_y;
    }

    max_left = (long) resize->surface_width - src_width;
    max_top = (long) resize->surface_height - src_height;

    source_rect.left = gfx_d3d9_screen_resize_clamp_long(
            center_x - src_width / 2,
            0,
            max_left);
    source_rect.top = gfx_d3d9_screen_resize_clamp_long(
            center_y - src_height / 2,
            0,
            max_top);
    source_rect.right = source_rect.left + src_width;
    source_rect.bottom = source_rect.top + src_height;

    if (use_custom_resize) {
        // 缩放插件，直接铺满virtual_dest_rect
        virtual_dest_rect.left = 0;
        virtual_dest_rect.top = 0;
        virtual_dest_rect.right = (LONG) present_width;
        virtual_dest_rect.bottom = (LONG) present_height;
    } else {
        // 窗口缩放，计算等比例缩放
        gfx_d3d9_screen_resize_compute_virtual_dest_rect(
                viewport.Width,
                viewport.Height,
                present_width,
                present_height,
                &virtual_dest_rect);
    }

    gfx_d3d9_screen_resize_map_rect(
            &virtual_dest_rect,
            present_width,
            present_height,
            desc.Width,
            desc.Height,
            &dest_rect);

    /*
     * 这里直接复用本帧已经算好的 viewport / present / content 数据，避免
     * overlay 和调试面板再通过 GetRenderTarget / GetViewport 重复查询一次。
     */
    gfx_d3d9_screen_resize_update_status(
            &desc,
            &viewport,
            present_width,
            present_height,
            &virtual_dest_rect,
            use_custom_resize);

    filter = use_custom_resize && !gfx_config.screenresize.linear_filter
            ? D3DTEXF_POINT
            : D3DTEXF_LINEAR;

    /*
     * 在绘制画面之前清除黑边区域，不然会留下上一帧的overlay残影（如果把overlay拖到游戏画面外）
     */
    if (dest_rect.left > 0
            || dest_rect.top > 0
            || dest_rect.right < (LONG) desc.Width
            || dest_rect.bottom < (LONG) desc.Height) {
        gfx_d3d9_screen_resize_fill_bars(resize->device, &desc, &dest_rect);
    }

    // 将中间 Surface 的 source_rect 拉伸绘制到 BackBuffer 的 dest_rect。
    hr = IDirect3DDevice9_StretchRect(
            resize->device,
            resize->surface,
            &source_rect,
            target,
            &dest_rect,
            filter);

    if (FAILED(hr)) {
        goto end;
    }

end:
    if (target != NULL) {
        IDirect3DSurface9_Release(target);
    }
}

bool gfx_d3d9_screen_resize_runtime_is_available(void)
{
    return gfx_d3d9_screen_resize_active != NULL;
}

bool gfx_d3d9_screen_resize_get_cached_status(struct gfx_screen_resize_status *status)
{
    if (status == NULL) {
        return false;
    }

    if (!gfx_d3d9_screen_resize_status_valid) {
        return false;
    }

    *status = gfx_d3d9_screen_resize_status;
    return true;
}
