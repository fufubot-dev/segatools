#include <windows.h>

#include <process.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "util/dll-bind.h"
#include "util/dprintf.h"
#include "util/env.h"
#include "util/fg-detect.h"
#include "util/overlay_controls_ipc.h"
#include "util/touch-observer.h"

#include "chuniio.h"
#include "hook/table.h"
#include <assert.h>

#define DLL_MAX_COUNT 16
#define MUX_CONTROL_KEYBOARD_ALL_TOGGLE 1
#define MUX_CONTROL_KEYBOARD_FUNCTION_TOGGLE 2
#define MUX_CONTROL_KEYBOARD_AIR_TOGGLE 3
#define MUX_CONTROL_KEYBOARD_TOUCH_TOGGLE 4
#define MUX_CONTROL_MODULE_SHIFT 24
#define MUX_CONTROL_MODULE_MASK 0x7f
#define MUX_CONTROL_ID_MASK 0x00ffffff

struct chuni_io_mux_config {
    wchar_t dlls[DLL_MAX_COUNT][MAX_PATH];
    size_t dll_count;

    uint8_t foreground_only;
    uint8_t foreground_keyboard_only;
    uint8_t keyboard_input;
    uint8_t keyboard_function_input;
    uint8_t keyboard_air_input;
    uint8_t keyboard_touch_input;
    uint8_t keyboard_shield;

    uint8_t vk_test[8];
    uint8_t vk_service[8];
    uint8_t vk_coin[8];
    uint8_t vk_ir_emu[8];
    uint8_t vk_ir[6];
    uint8_t vk_cell[32];
    wchar_t foreground_window_title[MAX_PATH];
};

static struct chuni_io_mux_config chuni_io_mux_cfg;
static bool chuni_io_mux_fgdet_enabled;
static bool chuni_io_mux_keyboard_all_enabled = true;
static bool chuni_io_mux_keyboard_function_enabled = true;
static bool chuni_io_mux_keyboard_air_enabled = true;
static bool chuni_io_mux_keyboard_touch_enabled = true;
static LONG chuni_io_mux_keyboard_child_command_ids[DLL_MAX_COUNT][4];
static volatile uint8_t chuni_io_mux_shielded_vk[256];
static bool chuni_io_mux_overlay_dirty = true;
static SRWLOCK chuni_io_mux_overlay_lock = SRWLOCK_INIT;
static SRWLOCK chuni_io_mux_slider_lock = SRWLOCK_INIT;
static struct overlay_controls_ipc_shared chuni_io_mux_next_overlay_state;
static HANDLE chuni_io_mux_overlay_thread;
static volatile LONG chuni_io_mux_overlay_thread_started;
static const bool chuni_io_mux_overlay_debug = false;

static const wchar_t *default_dll_paths[] = {
    L"chunicontroller.dll",
    L"nativepassthrough.dll",
    L"brokenithm.dll",
    L"chuniio.dll"
};
static const size_t default_dll_count = _countof(default_dll_paths);

static const int chuni_io_mux_default_cells[] = {
    'L', 'L', 'L', 'L',
    'K', 'K', 'K', 'K',
    'J', 'J', 'J', 'J',
    'H', 'H', 'H', 'H',
    'G', 'G', 'G', 'G',
    'F', 'F', 'F', 'F',
    'D', 'D', 'D', 'D',
    'S', 'S', 'S', 'S',
};

static const int chuni_io_mux_default_ir[] = {
    '4', '5', '6', '7', '8', '9'
};

typedef struct chuni_dll
{
    uint16_t api_version;
    uint8_t led_disabled_mask;
    HINSTANCE module;
    bool touch_observer_native;
    wchar_t path[MAX_PATH];
    HRESULT(*jvs_init)
    (void);
    void (*jvs_poll)(uint8_t *opbtn, uint8_t *beams);
    void (*jvs_read_coin_counter)(uint16_t *total);
    HRESULT(*slider_init)
    (void);
    void (*slider_start)(chuni_io_slider_callback_t callback);
    void (*slider_stop)(void);
    void (*slider_set_leds)(const uint8_t *rgb);
    HRESULT (*led_init)(uint8_t nth);
    void (*led_set_colors)(uint8_t nth, const uint8_t *rgb);
    BOOL (*overlay_command)(LONG command_id, LONG command_value, const char *command_text);
} chuniio_dll_t;

typedef struct chuniio_state
{
    uint8_t slider[32];
} chuniio_state_t;

struct mux_overlay_controls_state {
    HANDLE mapping;
    struct overlay_controls_ipc_shared *shared;
    LONG last_command_seq;
    bool initialized;
};

struct mux_overlay_controls_source {
    HANDLE mapping;
    void *view;
    struct overlay_controls_ipc_shared *shared;
    LONG last_publish_seq;
};

static const char *chuniio_mux_source_provider(size_t index);
static const char *chuniio_mux_source_status(size_t index);
static LONG chuniio_mux_source_publish_seq(size_t index);
static LONG chuniio_mux_source_item_count(size_t index);
static bool chuniio_mux_source_copy_item(
        size_t index,
        LONG item_index,
        struct overlay_control_item *dst_item);
static int chuniio_mux_keyboard_toggle_index(
        const struct overlay_control_item *item);
static void chuniio_mux_source_send_command(
        size_t index,
        LONG command_id,
        LONG command_value,
        const char *command_text);
static void chuniio_mux_controls_start_thread(void);
static unsigned int __stdcall chuniio_mux_controls_thread(void *ctx);
static void chuniio_mux_rebuild_shield_table(void);

const struct dll_bind_sym chuni_dll_syms[] = {
    {
        .sym = "chuni_io_jvs_init",
        .off = offsetof(struct chuni_dll, jvs_init),
    },
    {
        .sym = "chuni_io_jvs_poll",
        .off = offsetof(struct chuni_dll, jvs_poll),
    },
    {
        .sym = "chuni_io_jvs_read_coin_counter",
        .off = offsetof(struct chuni_dll, jvs_read_coin_counter),
    },
    {
        .sym = "chuni_io_slider_init",
        .off = offsetof(struct chuni_dll, slider_init),
    },
    {
        .sym = "chuni_io_slider_start",
        .off = offsetof(struct chuni_dll, slider_start),
    },
    {
        .sym = "chuni_io_slider_stop",
        .off = offsetof(struct chuni_dll, slider_stop),
    },
    {
        .sym = "chuni_io_slider_set_leds",
        .off = offsetof(struct chuni_dll, slider_set_leds),
    }
};

const struct dll_bind_sym chuni_dll_airled_syms[] = {
    {
        .sym = "chuni_io_led_set_colors",
        .off = offsetof(struct chuni_dll, led_set_colors),
    },
    {
        .sym = "chuni_io_led_init",
        .off = offsetof(struct chuni_dll, led_init),
    }
};

static chuniio_dll_t dll_modules[DLL_MAX_COUNT];
static chuniio_state_t dll_states[DLL_MAX_COUNT];
static struct mux_overlay_controls_state mux_overlay_controls;
static struct mux_overlay_controls_source mux_overlay_sources[DLL_MAX_COUNT];

static size_t chuniio_mux_get_count(void)
{
    return chuni_io_mux_cfg.dll_count > 0 ? chuni_io_mux_cfg.dll_count : default_dll_count;
}

static void chuniio_mux_get_self_path(wchar_t *path, size_t count)
{
    HMODULE module;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';
    module = NULL;

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR) chuniio_mux_get_self_path,
            &module)) {
        return;
    }

    GetModuleFileNameW(module, path, (DWORD) count);
}

static const char *chuniio_mux_get_controls_source_name(size_t index)
{
    const char *provider;
    const wchar_t *name;
    const wchar_t *slash;
    static char buf[DLL_MAX_COUNT][OVERLAY_CONTROLS_PROVIDER_LEN];

    if (index >= DLL_MAX_COUNT) {
        return "plugin";
    }

    provider = chuniio_mux_source_provider(index);

    if (provider != NULL && provider[0] != '\0') {
        return provider;
    }

    if (dll_modules[index].path[0] == L'\0') {
        return "plugin";
    }

    slash = wcsrchr(dll_modules[index].path, L'\\');

    if (slash == NULL) {
        slash = wcsrchr(dll_modules[index].path, L'/');
    }

    name = slash != NULL ? slash + 1 : dll_modules[index].path;
    WideCharToMultiByte(
            CP_UTF8,
            0,
            name,
            -1,
            buf[index],
            sizeof(buf[index]),
            NULL,
            NULL);
    buf[index][sizeof(buf[index]) - 1] = '\0';

    return buf[index][0] != '\0' ? buf[index] : "plugin";
}

static void chuniio_mux_controls_connect_source(size_t index)
{
    char mapping_name[64];

    if (index >= DLL_MAX_COUNT || dll_modules[index].path[0] == L'\0') {
        return;
    }

    if (mux_overlay_sources[index].shared != NULL) {
        return;
    }

    overlay_controls_ipc_format_name_w(
            mapping_name,
            sizeof(mapping_name),
            dll_modules[index].path);

    mux_overlay_sources[index].mapping = OpenFileMappingA(
            FILE_MAP_ALL_ACCESS,
            FALSE,
            mapping_name);

    if (mux_overlay_sources[index].mapping == NULL) {
        return;
    }

    if (chuni_io_mux_overlay_debug) {
        dprintf(
                "chuniio-mux: connected overlay child=%u path=%S mapping=%s\n",
                (unsigned int) index,
                dll_modules[index].path,
                mapping_name);
    }

    mux_overlay_sources[index].view = MapViewOfFile(
            mux_overlay_sources[index].mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(struct overlay_controls_ipc_shared));

    if (mux_overlay_sources[index].view != NULL) {
        mux_overlay_sources[index].shared =
                (struct overlay_controls_ipc_shared *) mux_overlay_sources[index].view;
        mux_overlay_sources[index].last_publish_seq = -1;
        return;
    }

    CloseHandle(mux_overlay_sources[index].mapping);
    mux_overlay_sources[index].mapping = NULL;
}

static void chuniio_mux_controls_init(void)
{
    wchar_t key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (mux_overlay_controls.initialized) {
        return;
    }

    memset(&mux_overlay_controls, 0, sizeof(mux_overlay_controls));
    chuniio_mux_get_self_path(key_path, _countof(key_path));
    overlay_controls_ipc_format_name_w(mapping_name, sizeof(mapping_name), key_path);

    mux_overlay_controls.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*mux_overlay_controls.shared),
            mapping_name);

    if (mux_overlay_controls.mapping == NULL) {
        mux_overlay_controls.initialized = true;
        return;
    }

    error = GetLastError();
    mux_overlay_controls.shared =
            (struct overlay_controls_ipc_shared *) MapViewOfFile(
                    mux_overlay_controls.mapping,
                    FILE_MAP_ALL_ACCESS,
                    0,
                    0,
                    sizeof(*mux_overlay_controls.shared));

    if (mux_overlay_controls.shared == NULL) {
        CloseHandle(mux_overlay_controls.mapping);
        mux_overlay_controls.mapping = NULL;
        mux_overlay_controls.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(mux_overlay_controls.shared, 0, sizeof(*mux_overlay_controls.shared));
    }

    mux_overlay_controls.last_command_seq =
            mux_overlay_controls.shared->command_seq;
    mux_overlay_controls.initialized = true;
}

static void chuniio_mux_controls_publish(void)
{
    struct overlay_controls_ipc_shared *next_state = &chuni_io_mux_next_overlay_state;
    char status[OVERLAY_CONTROLS_STATUS_LEN];
    LONG item_count;
    LONG prev_item_count;
    LONG publish_seq;
    size_t count;
    bool truncated;
    bool any_changed;

    AcquireSRWLockExclusive(&chuni_io_mux_overlay_lock);

    chuniio_mux_controls_init();

    if (mux_overlay_controls.shared == NULL) {
        ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
        return;
    }

    count = chuniio_mux_get_count();
    any_changed = chuni_io_mux_overlay_dirty;

    for (size_t i = 0; i < count; i++) {
        bool was_connected;

        if (dll_modules[i].api_version == 0) {
            continue;
        }

        was_connected = mux_overlay_sources[i].view != NULL;
        chuniio_mux_controls_connect_source(i);

        if (mux_overlay_sources[i].view == NULL) {
            continue;
        }

        publish_seq = chuniio_mux_source_publish_seq(i);
        if (!was_connected || publish_seq != mux_overlay_sources[i].last_publish_seq) {
            mux_overlay_sources[i].last_publish_seq = publish_seq;
            any_changed = true;
        }
    }

    if (!any_changed) {
        ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
        return;
    }

    chuni_io_mux_overlay_dirty = false;
    next_state->api_version = OVERLAY_CONTROLS_API_VERSION;
    memset(next_state->provider, 0, sizeof(next_state->provider));
    memset(next_state->title, 0, sizeof(next_state->title));
    memset(next_state->status, 0, sizeof(next_state->status));
    strncpy(
            next_state->provider,
            "chuniio-mux",
            sizeof(next_state->provider) - 1);
    next_state->provider[sizeof(next_state->provider) - 1] = '\0';
    strncpy(
            next_state->title,
            "Plugin Controls",
            sizeof(next_state->title) - 1);
    next_state->title[sizeof(next_state->title) - 1] = '\0';

    status[0] = '\0';
    item_count = 0;
    truncated = false;
    memset(
            chuni_io_mux_keyboard_child_command_ids,
            0,
            sizeof(chuni_io_mux_keyboard_child_command_ids));

    for (size_t i = 0; i < count; i++) {
        const char *source_name;
        LONG source_count;

        if (dll_modules[i].api_version == 0) {
            continue;
        }

        if (mux_overlay_sources[i].mapping == NULL || mux_overlay_sources[i].view == NULL) {
            continue;
        }

        source_count = chuniio_mux_source_item_count(i);

        if (source_count > OVERLAY_CONTROLS_MAX_ITEMS) {
            source_count = OVERLAY_CONTROLS_MAX_ITEMS;
        }

        source_name = chuniio_mux_get_controls_source_name(i);

        if (chuniio_mux_source_status(i)[0] != '\0') {
            if (status[0] != '\0') {
                strncat_s(status, sizeof(status), " | ", _TRUNCATE);
            }

            strncat_s(status, sizeof(status), source_name, _TRUNCATE);
            strncat_s(status, sizeof(status), ": ", _TRUNCATE);
            strncat_s(
                    status,
                    sizeof(status),
                    chuniio_mux_source_status(i),
                    _TRUNCATE);
        }

        for (LONG j = 0; j < source_count; j++) {
            struct overlay_control_item *dst_item;

            if (item_count >= OVERLAY_CONTROLS_MAX_ITEMS) {
                truncated = true;
                break;
            }

            dst_item = &next_state->items[item_count++];
            memset(dst_item, 0, sizeof(*dst_item));

            if (!chuniio_mux_source_copy_item(i, j, dst_item)) {
                item_count--;
                continue;
            }

            int keyboard_toggle_index =
                    chuniio_mux_keyboard_toggle_index(dst_item);

            if (keyboard_toggle_index >= 0) {
                chuni_io_mux_keyboard_child_command_ids[i][keyboard_toggle_index] =
                        (LONG) (((i + 1) << MUX_CONTROL_MODULE_SHIFT) |
                        (dst_item->id & MUX_CONTROL_ID_MASK));
                item_count--;
                continue;
            }

            dst_item->id =
                    (LONG) (((i + 1) << MUX_CONTROL_MODULE_SHIFT) |
                    (dst_item->id & MUX_CONTROL_ID_MASK));

            if (dst_item->group[0] != '\0') {
                char nested_group[OVERLAY_CONTROLS_GROUP_LEN];

                strncpy(nested_group, dst_item->group, sizeof(nested_group) - 1);
                nested_group[sizeof(nested_group) - 1] = '\0';
                strncpy(dst_item->group, source_name, sizeof(dst_item->group) - 1);
                dst_item->group[sizeof(dst_item->group) - 1] = '\0';
                if (dst_item->group[0] != '\0') {
                    strncat_s(dst_item->group, sizeof(dst_item->group), " / ", _TRUNCATE);
                }
                strncat_s(dst_item->group, sizeof(dst_item->group), nested_group, _TRUNCATE);
            } else {
                strncpy(dst_item->group, source_name, sizeof(dst_item->group) - 1);
                dst_item->group[sizeof(dst_item->group) - 1] = '\0';
            }
        }

        if (truncated) {
            break;
        }
    }

    if (item_count + 4 <= OVERLAY_CONTROLS_MAX_ITEMS) {
        memset(&next_state->items[item_count], 0, 4 * sizeof(next_state->items[0]));
        next_state->items[item_count].id = MUX_CONTROL_KEYBOARD_ALL_TOGGLE;
        next_state->items[item_count].kind = OVERLAY_CONTROL_KIND_TOGGLE;
        next_state->items[item_count].value =
                chuni_io_mux_keyboard_all_enabled ? 1 : 0;
        strncpy(
                next_state->items[item_count].group,
                "chuniio-mux / Debug / Keyboard",
                sizeof(next_state->items[item_count].group) - 1);
        strncpy(
                next_state->items[item_count].label,
                "Keyboard: All",
                sizeof(next_state->items[item_count].label) - 1);
        strncpy(
                next_state->items[item_count].help,
                "Master switch for local keyboard test inputs",
                sizeof(next_state->items[item_count].help) - 1);
        item_count++;
        next_state->items[item_count].id = MUX_CONTROL_KEYBOARD_FUNCTION_TOGGLE;
        next_state->items[item_count].kind = OVERLAY_CONTROL_KIND_TOGGLE;
        next_state->items[item_count].value =
                chuni_io_mux_keyboard_function_enabled ? 1 : 0;
        strncpy(
                next_state->items[item_count].group,
                "chuniio-mux / Debug / Keyboard",
                sizeof(next_state->items[item_count].group) - 1);
        strncpy(
                next_state->items[item_count].label,
                "Keyboard: Function",
                sizeof(next_state->items[item_count].label) - 1);
        strncpy(
                next_state->items[item_count].help,
                "Enable Test, Service, Coin, and card scan keyboard inputs",
                sizeof(next_state->items[item_count].help) - 1);
        item_count++;
        next_state->items[item_count].id = MUX_CONTROL_KEYBOARD_AIR_TOGGLE;
        next_state->items[item_count].kind = OVERLAY_CONTROL_KIND_TOGGLE;
        next_state->items[item_count].value =
                chuni_io_mux_keyboard_air_enabled ? 1 : 0;
        strncpy(
                next_state->items[item_count].group,
                "chuniio-mux / Debug / Keyboard",
                sizeof(next_state->items[item_count].group) - 1);
        strncpy(
                next_state->items[item_count].label,
                "Keyboard: AIR",
                sizeof(next_state->items[item_count].label) - 1);
        strncpy(
                next_state->items[item_count].help,
                "Enable AIR keyboard simulation inputs",
                sizeof(next_state->items[item_count].help) - 1);
        item_count++;
        next_state->items[item_count].id = MUX_CONTROL_KEYBOARD_TOUCH_TOGGLE;
        next_state->items[item_count].kind = OVERLAY_CONTROL_KIND_TOGGLE;
        next_state->items[item_count].value =
                chuni_io_mux_keyboard_touch_enabled ? 1 : 0;
        strncpy(
                next_state->items[item_count].group,
                "chuniio-mux / Debug / Keyboard",
                sizeof(next_state->items[item_count].group) - 1);
        strncpy(
                next_state->items[item_count].label,
                "Keyboard: Touch Slider",
                sizeof(next_state->items[item_count].label) - 1);
        strncpy(
                next_state->items[item_count].help,
                "Enable ground slider keyboard simulation inputs",
                sizeof(next_state->items[item_count].help) - 1);
        item_count++;
    } else {
        truncated = true;
    }

    next_state->item_count = item_count;

    if (truncated) {
        if (status[0] != '\0') {
            strncat_s(status, sizeof(status), " | ", _TRUNCATE);
        }

        strncat_s(status, sizeof(status), "Some plugin controls were truncated", _TRUNCATE);
    }

    strncpy(
            next_state->status,
            status,
            sizeof(next_state->status) - 1);
    next_state->status[sizeof(next_state->status) - 1] = '\0';

    prev_item_count = mux_overlay_controls.shared->item_count;
    if (prev_item_count < 0 || prev_item_count > OVERLAY_CONTROLS_MAX_ITEMS) {
        prev_item_count = OVERLAY_CONTROLS_MAX_ITEMS;
    }

    if (mux_overlay_controls.shared->api_version == next_state->api_version
            && prev_item_count == next_state->item_count
            && strcmp(mux_overlay_controls.shared->provider, next_state->provider) == 0
            && strcmp(mux_overlay_controls.shared->title, next_state->title) == 0
            && strcmp(mux_overlay_controls.shared->status, next_state->status) == 0
            && memcmp(
                    mux_overlay_controls.shared->items,
                    next_state->items,
                    (size_t) item_count * sizeof(next_state->items[0])) == 0) {
        ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
        return;
    }

    mux_overlay_controls.shared->api_version = next_state->api_version;
    memcpy(
            mux_overlay_controls.shared->provider,
            next_state->provider,
            sizeof(next_state->provider));
    memcpy(
            mux_overlay_controls.shared->title,
            next_state->title,
            sizeof(next_state->title));
    if (item_count > 0) {
        memcpy(
                mux_overlay_controls.shared->items,
                next_state->items,
                (size_t) item_count * sizeof(next_state->items[0]));
    }
    if (prev_item_count > item_count) {
        memset(
                &mux_overlay_controls.shared->items[item_count],
                0,
                (size_t) (prev_item_count - item_count) * sizeof(next_state->items[0]));
    }
    mux_overlay_controls.shared->item_count = next_state->item_count;
    memcpy(
            mux_overlay_controls.shared->status,
            next_state->status,
            sizeof(next_state->status));

    InterlockedIncrement(&mux_overlay_controls.shared->publish_seq);
    ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
}

static void chuniio_mux_controls_handle_command(void)
{
    LONG command_id;
    LONG module_no;
    LONG seq;
    size_t index;

    AcquireSRWLockExclusive(&chuni_io_mux_overlay_lock);

    chuniio_mux_controls_init();

    if (mux_overlay_controls.shared == NULL) {
        ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
        return;
    }

    seq = mux_overlay_controls.shared->command_seq;

    if (seq == mux_overlay_controls.last_command_seq) {
        ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
        return;
    }

    command_id = mux_overlay_controls.shared->command_id;
    module_no = (command_id >> MUX_CONTROL_MODULE_SHIFT) & MUX_CONTROL_MODULE_MASK;

    dprintf(
            "chuniio-mux: overlay command id=%ld module=%ld value=%ld seq=%ld text=%s\n",
            command_id,
            module_no,
            mux_overlay_controls.shared->command_value,
            seq,
            mux_overlay_controls.shared->command_text);

    if (module_no == 0 && command_id >= MUX_CONTROL_KEYBOARD_ALL_TOGGLE
            && command_id <= MUX_CONTROL_KEYBOARD_TOUCH_TOGGLE) {
        int keyboard_toggle_index = (int) command_id - 1;

        switch (command_id) {
        case MUX_CONTROL_KEYBOARD_ALL_TOGGLE:
            chuni_io_mux_keyboard_all_enabled =
                    mux_overlay_controls.shared->command_value != 0;
            if (!chuni_io_mux_keyboard_all_enabled) {
                chuni_io_mux_keyboard_function_enabled = false;
                chuni_io_mux_keyboard_air_enabled = false;
                chuni_io_mux_keyboard_touch_enabled = false;
            }
            break;
        case MUX_CONTROL_KEYBOARD_FUNCTION_TOGGLE:
            chuni_io_mux_keyboard_function_enabled =
                    mux_overlay_controls.shared->command_value != 0;
            break;
        case MUX_CONTROL_KEYBOARD_AIR_TOGGLE:
            chuni_io_mux_keyboard_air_enabled =
                    mux_overlay_controls.shared->command_value != 0;
            break;
        case MUX_CONTROL_KEYBOARD_TOUCH_TOGGLE:
            chuni_io_mux_keyboard_touch_enabled =
                    mux_overlay_controls.shared->command_value != 0;
            break;
        }

        chuniio_mux_rebuild_shield_table();
        chuni_io_mux_overlay_dirty = true;

        for (size_t i = 0; i < DLL_MAX_COUNT; i++) {
            LONG encoded = chuni_io_mux_keyboard_child_command_ids[i][keyboard_toggle_index];

            if (encoded != 0) {
                LONG child_module_no =
                        (encoded >> MUX_CONTROL_MODULE_SHIFT) & MUX_CONTROL_MODULE_MASK;
                size_t child_index = (size_t) (child_module_no - 1);

                if (child_module_no > 0 && child_index < DLL_MAX_COUNT) {
                    dprintf(
                            "chuniio-mux: forwarding keyboard overlay command to child=%u id=%ld value=%ld\n",
                            (unsigned int) child_index,
                            encoded & MUX_CONTROL_ID_MASK,
                            mux_overlay_controls.shared->command_value);
                    chuniio_mux_source_send_command(
                            child_index,
                            encoded & MUX_CONTROL_ID_MASK,
                            mux_overlay_controls.shared->command_value,
                            NULL);
                }
            }
        }
    } else if (module_no > 0) {
        index = (size_t) (module_no - 1);

        if (index < DLL_MAX_COUNT) {
            chuniio_mux_controls_connect_source(index);

            if (mux_overlay_sources[index].view != NULL) {
                dprintf(
                        "chuniio-mux: forwarding overlay command to child=%u id=%ld value=%ld\n",
                        (unsigned int) index,
                        command_id & MUX_CONTROL_ID_MASK,
                        mux_overlay_controls.shared->command_value);
                chuniio_mux_source_send_command(
                        index,
                        command_id & MUX_CONTROL_ID_MASK,
                        mux_overlay_controls.shared->command_value,
                        mux_overlay_controls.shared->command_text);
            }
        }
    }

    mux_overlay_controls.last_command_seq = seq;
    InterlockedExchange(&mux_overlay_controls.shared->command_ack, seq);
    ReleaseSRWLockExclusive(&chuni_io_mux_overlay_lock);
}

static void chuniio_mux_controls_start_thread(void)
{
    uintptr_t thread;

    if (InterlockedCompareExchange(&chuni_io_mux_overlay_thread_started, 1, 0) != 0) {
        return;
    }

    thread = _beginthreadex(
            NULL,
            0,
            chuniio_mux_controls_thread,
            NULL,
            0,
            NULL);

    if (thread == 0) {
        InterlockedExchange(&chuni_io_mux_overlay_thread_started, 0);
        return;
    }

    chuni_io_mux_overlay_thread = (HANDLE) thread;
}

static unsigned int __stdcall chuniio_mux_controls_thread(void *ctx)
{
    (void) ctx;

    for (;;) {
        chuniio_mux_controls_handle_command();
        chuniio_mux_controls_publish();
        Sleep(20);
    }

    return 0;
}

static const char *chuniio_mux_source_provider(size_t index)
{
    if (index >= DLL_MAX_COUNT || mux_overlay_sources[index].view == NULL) {
        return "";
    }

    return mux_overlay_sources[index].shared->provider;
}

static const char *chuniio_mux_source_status(size_t index)
{
    if (index >= DLL_MAX_COUNT || mux_overlay_sources[index].view == NULL) {
        return "";
    }

    return mux_overlay_sources[index].shared->status;
}

static LONG chuniio_mux_source_publish_seq(size_t index)
{
    if (index >= DLL_MAX_COUNT || mux_overlay_sources[index].view == NULL) {
        return 0;
    }

    return mux_overlay_sources[index].shared->publish_seq;
}

static LONG chuniio_mux_source_item_count(size_t index)
{
    if (index >= DLL_MAX_COUNT || mux_overlay_sources[index].view == NULL) {
        return 0;
    }

    return mux_overlay_sources[index].shared->item_count;
}

static bool chuniio_mux_source_copy_item(
        size_t index,
        LONG item_index,
        struct overlay_control_item *dst_item)
{
    if (index >= DLL_MAX_COUNT
            || item_index < 0
            || item_index >= OVERLAY_CONTROLS_MAX_ITEMS
            || dst_item == NULL
            || mux_overlay_sources[index].view == NULL) {
        return false;
    }

    *dst_item = mux_overlay_sources[index].shared->items[item_index];

    return dst_item->id != 0
        && dst_item->kind != OVERLAY_CONTROL_KIND_NONE
        && dst_item->label[0] != '\0';
}

static int chuniio_mux_keyboard_toggle_index(
        const struct overlay_control_item *item)
{
    if (item == NULL || item->kind != OVERLAY_CONTROL_KIND_TOGGLE) {
        return -1;
    }

    if (strcmp(item->label, "Keyboard: All") == 0) {
        return 0;
    }

    if (strcmp(item->label, "Keyboard: Function") == 0) {
        return 1;
    }

    if (strcmp(item->label, "Keyboard: AIR") == 0) {
        return 2;
    }

    if (strcmp(item->label, "Keyboard: Touch Slider") == 0) {
        return 3;
    }

    return -1;
}

static void chuniio_mux_source_send_command(
        size_t index,
        LONG command_id,
        LONG command_value,
        const char *command_text)
{
    LONG seq;

    if (index >= DLL_MAX_COUNT || mux_overlay_sources[index].view == NULL) {
        return;
    }

    if (dll_modules[index].overlay_command != NULL) {
        dprintf(
                "chuniio-mux: direct child overlay command child=%u id=%ld value=%ld\n",
                (unsigned int) index,
                command_id,
                command_value);

        if (dll_modules[index].overlay_command(
                command_id,
                command_value,
                command_text)) {
            dprintf(
                    "chuniio-mux: direct child overlay command ok child=%u id=%ld value=%ld\n",
                    (unsigned int) index,
                    command_id,
                    command_value);
            return;
        }

        dprintf(
                "chuniio-mux: direct child overlay command failed, falling back to shared command queue\n");
    }

    mux_overlay_sources[index].shared->command_id = command_id;
    mux_overlay_sources[index].shared->command_value = command_value;
    if (command_text != NULL) {
        strncpy(
                mux_overlay_sources[index].shared->command_text,
                command_text,
                sizeof(mux_overlay_sources[index].shared->command_text) - 1);
        mux_overlay_sources[index].shared->command_text[
                sizeof(mux_overlay_sources[index].shared->command_text) - 1] = '\0';
    } else {
        mux_overlay_sources[index].shared->command_text[0] = '\0';
    }
    seq = InterlockedIncrement(&mux_overlay_sources[index].shared->command_seq);
    InterlockedExchange(&mux_overlay_sources[index].shared->command_ack, seq - 1);
    dprintf(
            "chuniio-mux: child command queued child=%u id=%ld value=%ld seq=%ld ack=%ld\n",
            (unsigned int) index,
            command_id,
            command_value,
            seq,
            mux_overlay_sources[index].shared->command_ack);
}

static bool check_keys(const uint8_t *keys, int n) {
    for (int i = 0; i < n; i++) {
        if (keys[i] == 0)
            break;
        if (GetAsyncKeyState(keys[i]) & 0x8000)
            return true;
    }
    return false;
}

static bool mux_background_keyboard_block_active(void)
{
    if (chuni_io_mux_fgdet_enabled) {
        fgdet_poll();
    }

    return chuni_io_mux_cfg.foreground_only != 0
            && chuni_io_mux_cfg.foreground_keyboard_only != 0
            && !fgdet_in_foreground();
}

static bool mux_keyboard_group_enabled(bool group_enabled)
{
    return chuni_io_mux_keyboard_all_enabled && group_enabled;
}

static bool check_mux_keys_for(const uint8_t *keys, int n, bool group_enabled)
{
    if (!mux_keyboard_group_enabled(group_enabled)) {
        return false;
    }

    if (mux_background_keyboard_block_active()) {
        return false;
    }

    return check_keys(keys, n);
}

static bool check_mux_function_keys(const uint8_t *keys, int n)
{
    return check_mux_keys_for(keys, n, chuni_io_mux_keyboard_function_enabled);
}

static void parse_keys(const wchar_t *str, uint8_t *out, int max) {
    memset(out, 0, max);
    if (!str || !str[0])
        return;

    wchar_t buffer[256];
    wcscpy_s(buffer, _countof(buffer), str);

    wchar_t *next_token = NULL;
    wchar_t *token = wcstok_s(buffer, L"|", &next_token);
    int count = 0;

    while (token != NULL && count < max) {
        while (*token == L' ')
            token++;
        if (*token == L'\0') {
            token = wcstok_s(NULL, L"|", &next_token);
            continue;
        }

        if (wcsncmp(token, L"0x", 2) == 0 || wcsncmp(token, L"0X", 2) == 0) {
            out[count++] = (uint8_t)wcstoul(token, NULL, 16);
        } else {
            out[count++] = (uint8_t)wcstoul(token, NULL, 10);
        }
        token = wcstok_s(NULL, L"|", &next_token);
    }
}

static bool key_binding_disabled(const uint8_t *keys, int n)
{
    if (keys == NULL) {
        return true;
    }

    return n > 0 && keys[0] == 0;
}

static void chuniio_mux_mark_keys(uint8_t *table, const uint8_t *keys, int n)
{
    if (keys == NULL) {
        return;
    }

    for (int i = 0; i < n; i++) {
        if (keys[i] == 0) {
            break;
        }
        table[keys[i]] = 1;
    }
}

static void chuniio_mux_rebuild_shield_table(void)
{
    static const uint8_t test_defaults[] = {0x31};
    static const uint8_t service_defaults[] = {0x32};
    static const uint8_t coin_defaults[] = {0x33, 0x7D};
    static const uint8_t card_scan_defaults[] = {VK_RETURN};
    uint8_t table[256];

    memset(table, 0, sizeof(table));

    /*
     * Always shield configured Test/Service/Coin keys from child DLLs because
     * chuniio-mux reads them globally. This prevents duplicate coin increments
     * and double-triggered function buttons across loaded sub-DLLs.
     */
    chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_test, 8);
    chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_service, 8);
    chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_coin, 8);

    if (chuni_io_mux_cfg.keyboard_shield != 0
            || !mux_keyboard_group_enabled(chuni_io_mux_keyboard_function_enabled)) {
        if (key_binding_disabled(chuni_io_mux_cfg.vk_test, 8)) {
            chuniio_mux_mark_keys(table, test_defaults, _countof(test_defaults));
        }
        if (key_binding_disabled(chuni_io_mux_cfg.vk_service, 8)) {
            chuniio_mux_mark_keys(table, service_defaults, _countof(service_defaults));
        }
        if (key_binding_disabled(chuni_io_mux_cfg.vk_coin, 8)) {
            chuniio_mux_mark_keys(table, coin_defaults, _countof(coin_defaults));
        }
        if (!mux_keyboard_group_enabled(chuni_io_mux_keyboard_function_enabled)) {
            chuniio_mux_mark_keys(table, card_scan_defaults, _countof(card_scan_defaults));
        }
    }

    if (!mux_keyboard_group_enabled(chuni_io_mux_keyboard_air_enabled)) {
        chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_ir_emu, 8);
        chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_ir, 6);
    }

    if (!mux_keyboard_group_enabled(chuni_io_mux_keyboard_touch_enabled)) {
        chuniio_mux_mark_keys(table, chuni_io_mux_cfg.vk_cell, 32);
    }

    for (int i = 0; i < 256; i++) {
        chuni_io_mux_shielded_vk[i] = table[i];
    }
}

static bool is_shielded_key(int vKey)
{
    return (unsigned int) vKey < 256 && chuni_io_mux_shielded_vk[(unsigned int) vKey] != 0;
}

static bool chuniio_mux_is_self_path(const wchar_t *path)
{
    const wchar_t *name;

    if (path == NULL) {
        return false;
    }

    name = wcsrchr(path, L'\\');
    if (name == NULL) {
        name = wcsrchr(path, L'/');
    }
    name = name != NULL ? name + 1 : path;

    return _wcsicmp(name, L"chuniio-mux.dll") == 0;
}

static bool chuni_io_coin;
static uint16_t chuni_io_coins;

// Hooking variables for Keyboard Shielding
static SHORT WINAPI hook_GetAsyncKeyState(int vKey);
static SHORT WINAPI hook_GetKeyState(int vKey);

static SHORT (WINAPI *next_GetAsyncKeyState)(int vKey);
static SHORT (WINAPI *next_GetKeyState)(int vKey);

static const struct hook_symbol shield_hook_syms[] = {
    {
        .name = "GetAsyncKeyState",
        .patch = hook_GetAsyncKeyState,
        .link = (void **) &next_GetAsyncKeyState,
    },
    {
        .name = "GetKeyState",
        .patch = hook_GetKeyState,
        .link = (void **) &next_GetKeyState,
    }
};

static SHORT WINAPI hook_GetAsyncKeyState(int vKey)
{
    if (is_shielded_key(vKey))
    {
        return 0;
    }
    if (next_GetAsyncKeyState)
        return next_GetAsyncKeyState(vKey);
    return 0; // fallback if hook fails
}

static SHORT WINAPI hook_GetKeyState(int vKey)
{
    if (is_shielded_key(vKey))
    {
        return 0;
    }
    if (next_GetKeyState)
        return next_GetKeyState(vKey);
    return 0;
}


static HRESULT chunidll_load(const wchar_t *path, chuniio_dll_t *chuni_dll)
{
    HINSTANCE module;
    const struct dll_bind_sym *sym, *airled_sym;
    uint16_t (*get_api_version)(void);
    HRESULT hr;

    memset(chuni_dll, 0, sizeof(*chuni_dll));

    if (chuniio_mux_is_self_path(path)) {
        dprintf("Chuniio Mux: Ignored self reference: %S\n", path);
        return E_INVALIDARG;
    }

    module = LoadLibraryW(path);
    if (module == NULL)
    {
        DWORD err = GetLastError();
        hr = HRESULT_FROM_WIN32(err);
        if (err == ERROR_MOD_NOT_FOUND) {
            dprintf("Chuniio Mux: Skipping missing/unavailable IO DLL: %S\n", path);
        } else {
            dprintf("Chuniio Mux: Skipping unavailable IO DLL (err=%lu, hr=%lx): %S\n",
                    (unsigned long) err, hr, path);
        }
        goto end;
    }

    for (size_t i = 0; i < DLL_MAX_COUNT; i++) {
        if (&dll_modules[i] != chuni_dll && dll_modules[i].module == module) {
            dprintf("Chuniio Mux: Ignored duplicate IO DLL: %S\n", path);
            FreeLibrary(module);
            return E_INVALIDARG;
        }
    }

    chuni_dll->module = module;
    chuni_dll->overlay_command =
            (BOOL (*)(LONG, LONG, const char *)) GetProcAddress(
                    module,
                    "chuni_io_overlay_command");

    if (GetModuleFileNameW(module, chuni_dll->path, _countof(chuni_dll->path)) == 0) {
        wcsncpy_s(chuni_dll->path, _countof(chuni_dll->path), path, _TRUNCATE);
    }

    /* Always shield child DLLs from reading mux-owned Test/Service/Coin keys */
    hook_table_apply(
            module,
            "user32.dll",
            shield_hook_syms,
            _countof(shield_hook_syms));

    get_api_version = (void *)GetProcAddress(module, "chuni_io_get_api_version");

    if (get_api_version != NULL)
    {
        chuni_dll->api_version = get_api_version();
    }
    else
    {
        chuni_dll->api_version = 0x0100;
        dprintf("Chuniio Mux: %S does not expose chuni_io_get_api_version, "
                "assuming API version 1.0.\n"
                "Please ask the developer to update their DLL.\n",
                path);
    }

    if (chuni_dll->api_version >= 0x0200)
    {
        hr = E_NOTIMPL;
        dprintf("Chuniio Mux: %S implements an unsupported "
                "API version (%#04x). Please update Mux IO.\n",
                path, chuni_dll->api_version);

        goto end;
    }

    sym = chuni_dll_syms;
    hr = dll_bind(chuni_dll, module, &sym, _countof(chuni_dll_syms));

    if (FAILED(hr))
    {
        dprintf("Chuniio Mux: %S does not provide function "
                "\"%s\". Please contact your IO DLL's developer for "
                "further assistance.\n",
                path, sym->sym);

        goto end;
    }

    airled_sym = chuni_dll_airled_syms;
    hr = dll_bind(chuni_dll, module, &airled_sym, _countof(chuni_dll_airled_syms));

    if (FAILED(hr))
    {
        // Optional IO feature, ignore if not present
        chuni_dll->led_set_colors = NULL;
        chuni_dll->led_init = NULL;
    }

    return S_OK;

end:
    memset(chuni_dll, 0, sizeof(*chuni_dll));
    if (module != NULL)
    {
        FreeLibrary(module);
    }
    return hr;
}


void chuni_io_mux_config_load(
        struct chuni_io_mux_config *cfg,
        const wchar_t *filename)
{
    wchar_t key[16];
    wchar_t val[256];

    assert(cfg != NULL);
    assert(filename != NULL);

    // Load dynamic DLL paths
    cfg->dll_count = 0;
    for (int i = 0; i < DLL_MAX_COUNT; i++)
    {
        wchar_t keyName[16];
        swprintf(keyName, _countof(keyName), L"dll%d", i + 1);

        wchar_t path[MAX_PATH];
        GetPrivateProfileStringW(L"chuniio-mux", keyName, L"", path, MAX_PATH, filename);

        if (path[0] == L'\0') {
            continue;
        }

        if (chuniio_mux_is_self_path(path)) {
            dprintf("chuniio-mux: ignored self reference in [chuniio-mux] %S=%S\n", keyName, path);
            continue;
        }

        wcsncpy_s(cfg->dlls[cfg->dll_count], _countof(cfg->dlls[cfg->dll_count]), path, _TRUNCATE);
        cfg->dll_count++;
    }

    // Load keys config
    cfg->foreground_only = GetPrivateProfileIntW(L"io4", L"foreground", 0, filename);
    cfg->foreground_keyboard_only = GetPrivateProfileIntW(
            L"io4",
            L"foregroundKeyboardOnly",
            0,
            filename);
    GetPrivateProfileStringW(
            L"window",
            L"chusanTitle",
            L"teaGfx DirectX Release",
            cfg->foreground_window_title,
            _countof(cfg->foreground_window_title),
            filename);

    cfg->keyboard_input =
            GetPrivateProfileIntW(L"keyboard", L"enable", 1, filename);
    cfg->keyboard_function_input =
            GetPrivateProfileIntW(L"keyboard", L"function", 1, filename);
    cfg->keyboard_air_input =
            GetPrivateProfileIntW(L"keyboard", L"air", 1, filename);
    cfg->keyboard_touch_input =
            GetPrivateProfileIntW(L"keyboard", L"touch", 1, filename);
    cfg->keyboard_shield =
            GetPrivateProfileIntW(L"keyboard", L"shield", 0, filename);

    GetPrivateProfileStringW(L"io3", L"test", L"0x31", val, _countof(val), filename);
    parse_keys(val, cfg->vk_test, 8);

    GetPrivateProfileStringW(L"io3", L"service", L"0x32", val, _countof(val), filename);
    parse_keys(val, cfg->vk_service, 8);

    GetPrivateProfileStringW(L"io3", L"coin", L"0x33", val, _countof(val), filename);
    parse_keys(val, cfg->vk_coin, 8);

    GetPrivateProfileStringW(L"io3", L"ir", L"0x20", val, _countof(val), filename);
    parse_keys(val, cfg->vk_ir_emu, 8);

    for (int i = 0 ; i < 6 ; i++) {
        swprintf(key, _countof(key), L"ir%i", i + 1);
        cfg->vk_ir[i] = GetPrivateProfileIntW(
                L"ir",
                key,
                chuni_io_mux_default_ir[i],
                filename);
    }

    for (int i = 0 ; i < 32 ; i++) {
        swprintf(key, _countof(key), L"cell%i", i + 1);
        cfg->vk_cell[i] = GetPrivateProfileIntW(
                L"slider",
                key,
                chuni_io_mux_default_cells[i],
                filename);
    }
}

uint16_t chuni_io_get_api_version(void)
{
    // Legacy API: for old segatools to read correct IR ordering
    return 0x0100;
}

HRESULT chuni_io_jvs_init(void)
{
    // Initialize config
    chuni_io_mux_config_load(&chuni_io_mux_cfg, get_config_path());
    chuni_io_mux_fgdet_enabled = chuni_io_mux_cfg.foreground_only != 0;
    chuni_io_mux_keyboard_all_enabled = chuni_io_mux_cfg.keyboard_input != 0;
    chuni_io_mux_keyboard_function_enabled =
            chuni_io_mux_cfg.keyboard_function_input != 0;
    chuni_io_mux_keyboard_air_enabled =
            chuni_io_mux_cfg.keyboard_air_input != 0;
    chuni_io_mux_keyboard_touch_enabled =
            chuni_io_mux_cfg.keyboard_touch_input != 0;
    chuniio_mux_rebuild_shield_table();
    chuni_io_mux_overlay_dirty = true;
    if (chuni_io_mux_fgdet_enabled) {
        fgdet_init(chuni_io_mux_cfg.foreground_window_title, false);
    }

    size_t count = chuniio_mux_get_count();

    size_t loaded_count = 0;

    memset(dll_modules, 0, sizeof(dll_modules));
    memset(dll_states, 0, sizeof(dll_states));
    memset(mux_overlay_sources, 0, sizeof(mux_overlay_sources));
    chuni_io_coin = false;
    chuni_io_coins = 0;

    for (size_t i = 0; i < count; i++)
    {
        HRESULT hr;

        const wchar_t* path = chuni_io_mux_cfg.dll_count > 0 ? chuni_io_mux_cfg.dlls[i] : default_dll_paths[i];

        hr = chunidll_load(path, dll_modules + i);
        if (FAILED(hr))
            continue;

        hr = dll_modules[i].jvs_init();
        if (FAILED(hr))
        {
            dprintf("%ls: jvs_init routine failed: %lx\n", path, hr);
            if (dll_modules[i].module != NULL) {
                FreeLibrary(dll_modules[i].module);
            }
            memset(&dll_modules[i], 0, sizeof(dll_modules[i]));
            continue;
        }

        dprintf("chuniio-mux: Loaded %ls successfully\n", path);
        loaded_count++;
    }

    dprintf("chuniio-mux: Total initialized %u/%u DLLs successfully\n", (unsigned int)loaded_count, (unsigned int)count);
    chuniio_mux_controls_publish();
    chuniio_mux_controls_start_thread();

    return S_OK;
}

void chuni_io_jvs_read_coin_counter(uint16_t *out)
{
    if (out == NULL)
    {
        return;
    }

    // Read coins managed directly by chuniio-mux
    if (check_mux_function_keys(chuni_io_mux_cfg.vk_coin, 8)) {
        if (!chuni_io_coin) {
            chuni_io_coin = true;
            chuni_io_coins++;
        }
    } else {
        chuni_io_coin = false;
    }

    uint16_t sum = chuni_io_coins, val;
    size_t count = chuniio_mux_get_count();

    // Poll sub DLLs even when background keyboard input is blocked; hardware
    // counters must stay monotonic across focus changes.
    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].jvs_read_coin_counter == NULL)
            continue;

        val = 0;
        dll_modules[i].jvs_read_coin_counter(&val);
        sum += val;
    }

    *out = sum;
}

void chuni_io_jvs_poll(uint8_t *out_opbtn, uint8_t *out_beams)
{
    uint8_t reduce_opbtn = 0, reduce_beams = 0;
    uint8_t opbtn, beams;
    bool allow_fn_keys;

    allow_fn_keys = mux_keyboard_group_enabled(chuni_io_mux_keyboard_function_enabled)
            && !mux_background_keyboard_block_active();

    // Report buttons mapped globally by chuniio-mux
    if (allow_fn_keys && check_keys(chuni_io_mux_cfg.vk_test, 8)) {
        reduce_opbtn |= 0x01; /* Test */
    }
    if (allow_fn_keys && check_keys(chuni_io_mux_cfg.vk_service, 8)) {
        reduce_opbtn |= 0x02; /* Service */
    }

    size_t count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].jvs_poll == NULL)
            continue;

        opbtn = 0;
        beams = 0;
        dll_modules[i].jvs_poll(&opbtn, &beams);

        reduce_opbtn |= opbtn;
        if (dll_modules[i].api_version >= 0x0101)
        {
            // Translate back to "incorrect" IR ordering for API 0x0100
            if (beams & 0x01)
                reduce_beams |= 0x02;
            if (beams & 0x02)
                reduce_beams |= 0x01;
            if (beams & 0x04)
                reduce_beams |= 0x08;
            if (beams & 0x08)
                reduce_beams |= 0x04;
            if (beams & 0x10)
                reduce_beams |= 0x20;
            if (beams & 0x20)
                reduce_beams |= 0x10;
        }
        else
        {
            reduce_beams |= beams;
        }
    }

    *out_opbtn = reduce_opbtn;
    *out_beams = reduce_beams;
}

HRESULT chuni_io_slider_init(void)
{
    size_t count = chuniio_mux_get_count();
    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].slider_init == NULL)
            continue;

        dll_modules[i].slider_init();
    }
    return S_OK;
}

static chuni_io_slider_callback_t master_cb;

static void slider_collector(int index, const uint8_t *state)
{
    chuni_io_slider_callback_t cb;
    uint8_t touches[32];
    size_t count;

    if (state == NULL || index < 0 || index >= DLL_MAX_COUNT) {
        return;
    }

    AcquireSRWLockExclusive(&chuni_io_mux_slider_lock);

    cb = master_cb;
    if (!cb)
    {
        ReleaseSRWLockExclusive(&chuni_io_mux_slider_lock);
        return;
    }

    /* Observe individual sources before merging. Callback time is not proof
       of a fresh hardware sample; leaf DLLs can replay their cached state. */
    touch_observer_report(index, state, 0,
            TOUCH_OBSERVER_CONNECTED | TOUCH_OBSERVER_VALID |
            (dll_modules[index].touch_observer_native
                    ? TOUCH_OBSERVER_NATIVE_SOURCE : 0));
    memset(touches, 0, sizeof(touches));
    memcpy(&dll_states[index].slider, state, 32);

    count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0) {
            continue;
        }

        for (int j = 0; j < 32; j++)
        {
            if (touches[j] < dll_states[i].slider[j])
            {
                touches[j] = dll_states[i].slider[j];
            }
        }
    }
    ReleaseSRWLockExclusive(&chuni_io_mux_slider_lock);

    cb(touches);
}

static void slider_cb0(const uint8_t *state) { slider_collector(0, state); }
static void slider_cb1(const uint8_t *state) { slider_collector(1, state); }
static void slider_cb2(const uint8_t *state) { slider_collector(2, state); }
static void slider_cb3(const uint8_t *state) { slider_collector(3, state); }
static void slider_cb4(const uint8_t *state) { slider_collector(4, state); }
static void slider_cb5(const uint8_t *state) { slider_collector(5, state); }
static void slider_cb6(const uint8_t *state) { slider_collector(6, state); }
static void slider_cb7(const uint8_t *state) { slider_collector(7, state); }
static void slider_cb8(const uint8_t *state) { slider_collector(8, state); }
static void slider_cb9(const uint8_t *state) { slider_collector(9, state); }
static void slider_cb10(const uint8_t *state) { slider_collector(10, state); }
static void slider_cb11(const uint8_t *state) { slider_collector(11, state); }
static void slider_cb12(const uint8_t *state) { slider_collector(12, state); }
static void slider_cb13(const uint8_t *state) { slider_collector(13, state); }
static void slider_cb14(const uint8_t *state) { slider_collector(14, state); }
static void slider_cb15(const uint8_t *state) { slider_collector(15, state); }


static const chuni_io_slider_callback_t slider_callbacks[] = {
    slider_cb0, slider_cb1, slider_cb2, slider_cb3,
    slider_cb4, slider_cb5, slider_cb6, slider_cb7,
    slider_cb8, slider_cb9, slider_cb10, slider_cb11,
    slider_cb12, slider_cb13, slider_cb14, slider_cb15
};

void chuni_io_slider_start(chuni_io_slider_callback_t callback)
{
    touch_observer_start("mux", get_config_path());
    size_t count = chuniio_mux_get_count();

    AcquireSRWLockExclusive(&chuni_io_mux_slider_lock);
    master_cb = callback;
    memset(dll_states, 0, sizeof(dll_states));
    ReleaseSRWLockExclusive(&chuni_io_mux_slider_lock);

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].module == NULL ||
                dll_modules[i].slider_start == NULL)
            continue;

        char source_name[64];
        const wchar_t *base = dll_modules[i].path;
        for (const wchar_t *p = base; *p; p++) {
            if (*p == L'\\' || *p == L'/') base = p + 1;
        }
        memset(source_name, 0, sizeof(source_name));
        WideCharToMultiByte(CP_UTF8, 0, base, -1, source_name,
                sizeof(source_name) - 1, NULL, NULL);
        if (!source_name[0]) snprintf(source_name, sizeof(source_name), "module-%u", (unsigned int) i);
        dll_modules[i].touch_observer_native = GetProcAddress(
                dll_modules[i].module, "chuni_io_touch_observer_native") != NULL;
        touch_observer_name(i, source_name);
        dll_modules[i].slider_start(slider_callbacks[i]);
    }
}

void chuni_io_slider_stop(void)
{
    size_t count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].slider_stop == NULL)
            continue;

        dll_modules[i].slider_stop();
    }
    touch_observer_stop();

    AcquireSRWLockExclusive(&chuni_io_mux_slider_lock);
    master_cb = NULL;
    memset(dll_states, 0, sizeof(dll_states));
    ReleaseSRWLockExclusive(&chuni_io_mux_slider_lock);
}

void chuni_io_slider_set_leds(const uint8_t *rgb)
{
    size_t count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || dll_modules[i].slider_set_leds == NULL)
            continue;

        dll_modules[i].slider_set_leds(rgb);
    }
}

HRESULT chuni_io_led_init(uint8_t nth)
{
    size_t count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || !dll_modules[i].led_init)
            continue;

        if (FAILED(dll_modules[i].led_init(nth)))
        {
            if (nth < 8) {
                dll_modules[i].led_disabled_mask |= (uint8_t) (1u << nth);
            }
        }
    }
    return S_OK;
}

void chuni_io_led_set_colors(uint8_t nth, const uint8_t *rgb)
{
    size_t count = chuniio_mux_get_count();

    for (size_t i = 0; i < count; i++)
    {
        if (dll_modules[i].api_version == 0 || !dll_modules[i].led_set_colors)
            continue;
        if (nth < 8 && (dll_modules[i].led_disabled_mask & (1u << nth)) != 0)
            continue;

        dll_modules[i].led_set_colors(nth, rgb);
    }
}
