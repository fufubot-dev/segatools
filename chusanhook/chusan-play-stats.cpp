#include "chusanhook/chusan-play-stats.h"

#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>

#include "external/imgui/imgui.h"

#include "chusanhook/chusan-patch.h"
#include "overlay/overlay-panel.h"
#include "util/dprintf.h"
#include "util/env.h"

#define CHUSAN_STATS_SECTION L"chusanPlayStats"
#define CHUSAN_STATS_USER_CONFIG_NAME L"chusan-play-stats.ini"

struct chusan_music_level {
    int level;
    int decimal;
};

struct chusan_music_info {
    std::string title;
    std::map<int, chusan_music_level> levels;
};

struct chusan_play_stats_config {
    bool enable;
    bool install_score_hook;
    bool install_music_hook;
    wchar_t config_path[MAX_PATH];
    wchar_t data_music_path[MAX_PATH];
    wchar_t option_root_path[MAX_PATH];
};

static const uint8_t chusan_stats_score_aob[] = {
    0x89, 0x81, 0x8c, 0x01, 0x00, 0x00,
};

static const uint8_t chusan_stats_music_aob[] = {
    0x8b, 0x46, 0x10, 0x89, 0x41, 0x10, 0x0f, 0xb6,
    0x46, 0x14, 0x88, 0x41, 0x14,
};

static uint8_t chusan_stats_score_orig[sizeof(chusan_stats_score_aob)];
static uint8_t chusan_stats_music_orig[sizeof(chusan_stats_music_aob)];
static uint8_t chusan_stats_score_cave[64];
static uint8_t chusan_stats_music_cave[96];
static struct chusan_code_hook chusan_stats_score_hook_def;
static struct chusan_code_hook chusan_stats_music_hook_def;

static volatile uint8_t *chusan_stats_score_hook;
static volatile uint8_t *chusan_stats_music_hook;
static volatile uint8_t *chusan_stats_score_ptr;
static volatile int chusan_stats_music_id;
static volatile int chusan_stats_music_type;
static volatile bool chusan_stats_hooks_ready;
static volatile bool chusan_stats_db_ready;
static volatile bool chusan_stats_config_ready;
static volatile bool chusan_stats_score_hooked;
static volatile bool chusan_stats_music_hooked;
static size_t chusan_stats_song_count;
static size_t chusan_stats_music_dirs_scanned;
static size_t chusan_stats_xml_files_seen;
static size_t chusan_stats_xml_files_loaded;
static size_t chusan_stats_xml_files_failed;
static char chusan_stats_last_xml_path[MAX_PATH];
static char chusan_stats_last_xml_error[128];
static char chusan_stats_config_path_text[MAX_PATH];
static char chusan_stats_data_music_path[MAX_PATH];
static char chusan_stats_option_root_path[MAX_PATH];
static struct chusan_play_stats_config chusan_stats_config;
static std::map<int, chusan_music_info> chusan_stats_music_db;

static void chusan_music_xml_draw(void *);

static const char *chusan_stats_diff_name(int type)
{
    static const char *const names[] = {
        "BASIC",
        "ADVANCED",
        "EXPERT",
        "MASTER",
        "ULTIMA",
        "WORLD'S END",
    };

    if (type < 0 || type >= (int) (sizeof(names) / sizeof(names[0]))) {
        return "UNKNOWN";
    }

    return names[type];
}

static void chusan_stats_format_constant(
        char *out,
        size_t out_count,
        const struct chusan_music_level *level)
{
    if (level == NULL || out == NULL || out_count == 0) {
        return;
    }

    snprintf(out, out_count, "%d.%d", level->level, level->decimal / 10);
    out[out_count - 1] = '\0';
}

static std::string chusan_stats_trim(const std::string &value)
{
    size_t first;
    size_t last;

    first = value.find_first_not_of(" \t\r\n");

    if (first == std::string::npos) {
        return std::string();
    }

    last = value.find_last_not_of(" \t\r\n");

    return value.substr(first, last - first + 1);
}

static bool chusan_stats_wide_to_utf8(
        const wchar_t *src,
        char *dst,
        size_t dst_count)
{
    int result;

    if (dst == NULL || dst_count == 0) {
        return false;
    }

    dst[0] = '\0';

    if (src == NULL || src[0] == L'\0') {
        return false;
    }

    result = WideCharToMultiByte(
            CP_UTF8,
            0,
            src,
            -1,
            dst,
            (int) dst_count,
            NULL,
            NULL);

    if (result == 0) {
        dst[0] = '\0';
        return false;
    }

    dst[dst_count - 1] = '\0';

    return true;
}

static bool chusan_stats_path_is_dir_w(const wchar_t *path)
{
    DWORD attrs;

    attrs = GetFileAttributesW(path);

    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static bool chusan_stats_path_is_file_w(const wchar_t *path)
{
    DWORD attrs;

    attrs = GetFileAttributesW(path);

    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static void chusan_stats_join_path_w(
        wchar_t *out,
        size_t out_count,
        const wchar_t *dir,
        const wchar_t *name)
{
    size_t len;

    if (out == NULL || out_count == 0) {
        return;
    }

    out[0] = L'\0';

    if (dir == NULL || dir[0] == L'\0') {
        return;
    }

    wcscpy_s(out, out_count, dir);
    len = wcslen(out);

    if (len > 0 && out[len - 1] != L'\\' && out[len - 1] != L'/') {
        wcscat_s(out, out_count, L"\\");
    }

    wcscat_s(out, out_count, name);
}

static void chusan_stats_make_default_user_config_path(
        wchar_t *out,
        size_t out_count)
{
    wchar_t local_appdata[MAX_PATH];
    wchar_t dir[MAX_PATH];

    out[0] = L'\0';
    local_appdata[0] = L'\0';

    if (GetEnvironmentVariableW(
            L"LOCALAPPDATA",
            local_appdata,
            _countof(local_appdata)) == 0
            || local_appdata[0] == L'\0') {
        wcscpy_s(out, out_count, L".\\chusan-play-stats.ini");
        return;
    }

    chusan_stats_join_path_w(
            dir,
            _countof(dir),
            local_appdata,
            L"fufubot_segatools");
    CreateDirectoryW(dir, NULL);
    chusan_stats_join_path_w(out, out_count, dir, CHUSAN_STATS_USER_CONFIG_NAME);
}

static bool chusan_stats_get_env_w(
        const wchar_t *name,
        wchar_t *out,
        size_t out_count)
{
    DWORD result;

    if (out == NULL || out_count == 0) {
        return false;
    }

    out[0] = L'\0';
    result = GetEnvironmentVariableW(name, out, (DWORD) out_count);

    if (result == 0 || result >= out_count || out[0] == L'\0') {
        out[0] = L'\0';
        return false;
    }

    return true;
}

static bool chusan_stats_get_env_bool(const wchar_t *name, bool *out)
{
    wchar_t value[32];

    if (out == NULL || !chusan_stats_get_env_w(name, value, _countof(value))) {
        return false;
    }

    if (_wcsicmp(value, L"1") == 0
            || _wcsicmp(value, L"true") == 0
            || _wcsicmp(value, L"yes") == 0
            || _wcsicmp(value, L"on") == 0) {
        *out = true;
        return true;
    }

    if (_wcsicmp(value, L"0") == 0
            || _wcsicmp(value, L"false") == 0
            || _wcsicmp(value, L"no") == 0
            || _wcsicmp(value, L"off") == 0) {
        *out = false;
        return true;
    }

    return false;
}

static void chusan_stats_resolve_config_path(
        wchar_t *out,
        size_t out_count,
        const wchar_t *main_ini)
{
    wchar_t configured[MAX_PATH];

    configured[0] = L'\0';

    if (chusan_stats_get_env_w(
            L"CHUSAN_PLAY_STATS_CONFIG_PATH",
            configured,
            _countof(configured))) {
        GetFullPathNameW(configured, (DWORD) out_count, out, NULL);

        if (chusan_stats_path_is_dir_w(out)) {
            chusan_stats_join_path_w(
                    out,
                    out_count,
                    out,
                    CHUSAN_STATS_USER_CONFIG_NAME);
        }

        return;
    }

    GetPrivateProfileStringW(
            CHUSAN_STATS_SECTION,
            L"configPath",
            L"",
            configured,
            _countof(configured),
            main_ini);

    if (configured[0] == L'\0') {
        chusan_stats_make_default_user_config_path(out, out_count);
        return;
    }

    GetFullPathNameW(configured, (DWORD) out_count, out, NULL);

    if (chusan_stats_path_is_dir_w(out)) {
        chusan_stats_join_path_w(
                out,
                out_count,
                out,
                CHUSAN_STATS_USER_CONFIG_NAME);
    }
}

static void chusan_stats_write_default_user_config(const wchar_t *path)
{
    if (path == NULL || path[0] == L'\0' || chusan_stats_path_is_file_w(path)) {
        return;
    }

    WritePrivateProfileStringW(CHUSAN_STATS_SECTION, L"enable", L"1", path);
    WritePrivateProfileStringW(CHUSAN_STATS_SECTION, L"installScoreHook", L"1", path);
    WritePrivateProfileStringW(CHUSAN_STATS_SECTION, L"installMusicHook", L"1", path);
    WritePrivateProfileStringW(CHUSAN_STATS_SECTION, L"dataMusicPath", L"", path);
}

static void chusan_stats_load_config(void)
{
    const wchar_t *main_ini;
    wchar_t user_ini[MAX_PATH];
    bool env_bool;

    memset(&chusan_stats_config, 0, sizeof(chusan_stats_config));
    main_ini = get_config_path();
    chusan_stats_resolve_config_path(user_ini, _countof(user_ini), main_ini);
    chusan_stats_write_default_user_config(user_ini);

    chusan_stats_config.enable =
            GetPrivateProfileIntW(CHUSAN_STATS_SECTION, L"enable", 1, main_ini) != 0
            && GetPrivateProfileIntW(CHUSAN_STATS_SECTION, L"enable", 1, user_ini) != 0;
    chusan_stats_config.install_score_hook =
            GetPrivateProfileIntW(CHUSAN_STATS_SECTION, L"installScoreHook", 1, user_ini) != 0;
    chusan_stats_config.install_music_hook =
            GetPrivateProfileIntW(CHUSAN_STATS_SECTION, L"installMusicHook", 1, user_ini) != 0;

    if (chusan_stats_get_env_bool(L"CHUSAN_PLAY_STATS_ENABLE", &env_bool)) {
        chusan_stats_config.enable = env_bool;
    }

    if (chusan_stats_get_env_bool(L"CHUSAN_PLAY_STATS_INSTALL_SCORE_HOOK", &env_bool)) {
        chusan_stats_config.install_score_hook = env_bool;
    }

    if (chusan_stats_get_env_bool(L"CHUSAN_PLAY_STATS_INSTALL_MUSIC_HOOK", &env_bool)) {
        chusan_stats_config.install_music_hook = env_bool;
    }

    wcscpy_s(chusan_stats_config.config_path, _countof(chusan_stats_config.config_path), user_ini);

    GetPrivateProfileStringW(
            CHUSAN_STATS_SECTION,
            L"dataMusicPath",
            L"",
            chusan_stats_config.data_music_path,
            _countof(chusan_stats_config.data_music_path),
            user_ini);

    chusan_stats_get_env_w(
            L"CHUSAN_PLAY_STATS_DATA_MUSIC_PATH",
            chusan_stats_config.data_music_path,
            _countof(chusan_stats_config.data_music_path));

    if (!chusan_stats_get_env_w(
            L"CHUSAN_PLAY_STATS_OPTION_ROOT_PATH",
            chusan_stats_config.option_root_path,
            _countof(chusan_stats_config.option_root_path))
            && GetPrivateProfileIntW(L"vfs", L"enable", 1, main_ini) != 0) {
        GetPrivateProfileStringW(
                L"vfs",
                L"option",
                L"",
                chusan_stats_config.option_root_path,
                _countof(chusan_stats_config.option_root_path),
                main_ini);
    }

    if (chusan_stats_config.option_root_path[0] == L'\0') {
        wcscpy_s(
                chusan_stats_config.option_root_path,
                _countof(chusan_stats_config.option_root_path),
                L"C:\\Mount\\Option");
    }

    chusan_stats_wide_to_utf8(
            chusan_stats_config.config_path,
            chusan_stats_config_path_text,
            sizeof(chusan_stats_config_path_text));
    chusan_stats_wide_to_utf8(
            chusan_stats_config.data_music_path,
            chusan_stats_data_music_path,
            sizeof(chusan_stats_data_music_path));
    chusan_stats_wide_to_utf8(
            chusan_stats_config.option_root_path,
            chusan_stats_option_root_path,
            sizeof(chusan_stats_option_root_path));

    dprintf("Chusan Play Stats: config %S\n", chusan_stats_config.config_path);
    chusan_stats_config_ready = true;
}

static bool chusan_stats_read_file(const char *path, std::string *out)
{
    HANDLE file;
    DWORD size;
    DWORD read;
    std::string data;

    file = CreateFileA(
            path,
            GENERIC_READ,
            FILE_SHARE_READ,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    size = GetFileSize(file, NULL);

    if (size == INVALID_FILE_SIZE || size == 0) {
        CloseHandle(file);
        return false;
    }

    data.resize(size);
    read = 0;

    if (!ReadFile(file, &data[0], size, &read, NULL) || read != size) {
        CloseHandle(file);
        return false;
    }

    CloseHandle(file);
    *out = data;

    return true;
}

static void chusan_stats_set_xml_error(const char *path, const char *error)
{
    if (path != NULL) {
        strncpy(chusan_stats_last_xml_path, path, sizeof(chusan_stats_last_xml_path) - 1);
        chusan_stats_last_xml_path[sizeof(chusan_stats_last_xml_path) - 1] = '\0';
    }

    if (error != NULL) {
        strncpy(chusan_stats_last_xml_error, error, sizeof(chusan_stats_last_xml_error) - 1);
        chusan_stats_last_xml_error[sizeof(chusan_stats_last_xml_error) - 1] = '\0';
    }
}

static std::string chusan_stats_tag_value(
        const std::string &xml,
        const char *tag,
        size_t from,
        size_t *end_pos)
{
    std::string open;
    std::string close;
    size_t begin;
    size_t value_begin;
    size_t value_end;

    open = std::string("<") + tag + ">";
    close = std::string("</") + tag + ">";

    begin = xml.find(open, from);

    if (begin == std::string::npos) {
        return std::string();
    }

    value_begin = begin + open.size();
    value_end = xml.find(close, value_begin);

    if (value_end == std::string::npos) {
        return std::string();
    }

    if (end_pos != NULL) {
        *end_pos = value_end + close.size();
    }

    return chusan_stats_trim(xml.substr(value_begin, value_end - value_begin));
}

static int chusan_stats_parse_music_id_from_path(const char *path)
{
    const char *end;
    const char *begin;
    const char *digits;

    end = strrchr(path, '\\');

    if (end == NULL) {
        return 0;
    }

    end--;

    while (end > path && (*end == '\\' || *end == '/')) {
        end--;
    }

    begin = end;

    while (begin > path && begin[-1] != '\\' && begin[-1] != '/') {
        begin--;
    }

    digits = begin;

    while (*digits != '\0' && (*digits < '0' || *digits > '9')) {
        digits++;
    }

    return atoi(digits);
}

static void chusan_stats_read_music_xml(const char *path)
{
    chusan_music_info info;
    std::string xml;
    std::string name_block;
    std::string title;
    size_t pos;
    int music_id;

    chusan_stats_xml_files_seen++;

    if (!chusan_stats_read_file(path, &xml)) {
        chusan_stats_xml_files_failed++;
        chusan_stats_set_xml_error(path, "read failed");
        return;
    }

    music_id = chusan_stats_parse_music_id_from_path(path);

    if (music_id <= 0) {
        chusan_stats_xml_files_failed++;
        chusan_stats_set_xml_error(path, "invalid music id in path");
        return;
    }

    name_block = chusan_stats_tag_value(xml, "name", 0, NULL);
    title = chusan_stats_tag_value(name_block, "str", 0, NULL);

    if (title.empty()) {
        title = chusan_stats_trim(name_block);
    }

    if (title.empty()) {
        title = path;
    }

    info.title = title;
    pos = 0;

    for (;;) {
        std::string block;
        std::string type_text;
        std::string level_text;
        std::string decimal_text;
        std::string enable_text;
        size_t next;
        chusan_music_level level;
        int type;

        block = chusan_stats_tag_value(xml, "MusicFumenData", pos, &next);

        if (block.empty()) {
            break;
        }

        type_text = chusan_stats_tag_value(
                chusan_stats_tag_value(block, "type", 0, NULL),
                "id",
                0,
                NULL);
        level_text = chusan_stats_tag_value(block, "level", 0, NULL);
        decimal_text = chusan_stats_tag_value(block, "levelDecimal", 0, NULL);
        enable_text = chusan_stats_tag_value(block, "enable", 0, NULL);

        type = atoi(type_text.c_str());

        if (type >= 0 && type <= 5 && enable_text != "false") {
            level.level = atoi(level_text.c_str());
            level.decimal = atoi(decimal_text.c_str());

            if (level.level > 0 || level.decimal > 0) {
                info.levels[type] = level;
            }
        }

        pos = next;
    }

    chusan_stats_music_db[music_id] = info;
    chusan_stats_xml_files_loaded++;
    chusan_stats_set_xml_error(path, "ok");
}

static void chusan_stats_scan_music_parent(const char *parent_dir)
{
    WIN32_FIND_DATAA find_data;
    HANDLE find;
    char pattern[MAX_PATH];

    snprintf(pattern, sizeof(pattern), "%s\\*", parent_dir);
    pattern[sizeof(pattern) - 1] = '\0';

    find = FindFirstFileA(pattern, &find_data);

    if (find == INVALID_HANDLE_VALUE) {
        return;
    }

    chusan_stats_music_dirs_scanned++;

    do {
        char music_xml[MAX_PATH];
        DWORD attrs;

        if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            continue;
        }

        if (strcmp(find_data.cFileName, ".") == 0 || strcmp(find_data.cFileName, "..") == 0) {
            continue;
        }

        snprintf(
                music_xml,
                sizeof(music_xml),
                "%s\\%s\\Music.xml",
                parent_dir,
                find_data.cFileName);
        music_xml[sizeof(music_xml) - 1] = '\0';

        attrs = GetFileAttributesA(music_xml);

        if (attrs == INVALID_FILE_ATTRIBUTES) {
            snprintf(
                    music_xml,
                    sizeof(music_xml),
                    "%s\\%s\\music.xml",
                    parent_dir,
                    find_data.cFileName);
            music_xml[sizeof(music_xml) - 1] = '\0';
        }

        chusan_stats_read_music_xml(music_xml);
    } while (FindNextFileA(find, &find_data));

    FindClose(find);
}

static void chusan_stats_load_music_db(void)
{
    WIN32_FIND_DATAA find_data;
    HANDLE find;
    char path[MAX_PATH];

    if (chusan_stats_config.data_music_path[0] != L'\0') {
        chusan_stats_wide_to_utf8(
                chusan_stats_config.data_music_path,
                path,
                sizeof(path));
    } else {
        char exe_path[MAX_PATH];
        char *slash;
        char base_dir[MAX_PATH];

        if (!GetModuleFileNameA(NULL, exe_path, sizeof(exe_path))) {
            return;
        }

        exe_path[sizeof(exe_path) - 1] = '\0';
        slash = strrchr(exe_path, '\\');

        if (slash != NULL) {
            *slash = '\0';
        }

        snprintf(base_dir, sizeof(base_dir), "%s", exe_path);
        base_dir[sizeof(base_dir) - 1] = '\0';

        snprintf(path, sizeof(path), "%s\\..\\data\\A000\\music", base_dir);
        path[sizeof(path) - 1] = '\0';

    }

    chusan_stats_scan_music_parent(path);

    if (chusan_stats_config.option_root_path[0] != L'\0') {
        chusan_stats_wide_to_utf8(
                chusan_stats_config.option_root_path,
                chusan_stats_option_root_path,
                sizeof(chusan_stats_option_root_path));
    }

    snprintf(path, sizeof(path), "%s\\*", chusan_stats_option_root_path);
    path[sizeof(path) - 1] = '\0';

    find = FindFirstFileA(path, &find_data);

    if (find != INVALID_HANDLE_VALUE) {
        do {
            char option_music[MAX_PATH];

            if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                continue;
            }

            if (strcmp(find_data.cFileName, ".") == 0 || strcmp(find_data.cFileName, "..") == 0) {
                continue;
            }

            snprintf(
                    option_music,
                    sizeof(option_music),
                    "%s\\%s\\music",
                    chusan_stats_option_root_path,
                    find_data.cFileName);
            option_music[sizeof(option_music) - 1] = '\0';
            chusan_stats_scan_music_parent(option_music);
        } while (FindNextFileA(find, &find_data));

        FindClose(find);
    }

    chusan_stats_song_count = chusan_stats_music_db.size();
    chusan_stats_db_ready = true;

    dprintf("Chusan Play Stats: loaded %u songs\n", (unsigned int) chusan_stats_song_count);
}

extern "C" void __cdecl chusan_play_stats_capture_music(void *music)
{
    uint8_t *ptr;
    int music_id;
    int music_type;

    if (music == NULL || IsBadReadPtr(music, 0x18)) {
        return;
    }

    ptr = (uint8_t *) music;
    music_id = *(int *) (ptr + 0x10);
    music_type = *(uint8_t *) (ptr + 0x14);

    if (music_id < 1 || music_id > 9999 || music_type < 0 || music_type > 5) {
        return;
    }

    if (chusan_stats_db_ready) {
        std::map<int, chusan_music_info>::const_iterator music_it;

        music_it = chusan_stats_music_db.find(music_id);

        if (music_it == chusan_stats_music_db.end()
                || music_it->second.levels.find(music_type)
                    == music_it->second.levels.end()) {
            return;
        }
    }

    chusan_stats_music_id = music_id;
    chusan_stats_music_type = music_type;
}

static bool chusan_stats_build_score_cave(
        struct chusan_code_hook *,
        uint8_t *target,
        uint8_t *cave,
        size_t cave_len,
        size_t *cave_used)
{
    if (cave_len < 17) {
        return false;
    }

    memcpy(chusan_stats_score_orig, target, sizeof(chusan_stats_score_orig));

    cave[0] = 0x89;
    cave[1] = 0x0d;
    *(uint32_t *) &cave[2] = (uint32_t) (uintptr_t) &chusan_stats_score_ptr;
    memcpy(cave + 6, chusan_stats_score_orig, sizeof(chusan_stats_score_orig));
    chusan_patch_write_jmp(cave + 12, target + sizeof(chusan_stats_score_aob), 5);
    *cave_used = 17;

    return true;
}

static bool chusan_stats_build_music_cave(
        struct chusan_code_hook *,
        uint8_t *target,
        uint8_t *cave,
        size_t cave_len,
        size_t *cave_used)
{
    size_t pos;

    if (cave_len < 32) {
        return false;
    }

    pos = 0;
    memcpy(chusan_stats_music_orig, target, sizeof(chusan_stats_music_orig));

    cave[pos++] = 0x60;
    cave[pos++] = 0x56;
    cave[pos++] = 0xe8;
    *(int32_t *) &cave[pos] = (int32_t) (
            (uintptr_t) chusan_play_stats_capture_music
            - ((uintptr_t) &cave[pos] + 4));
    pos += 4;
    cave[pos++] = 0x83;
    cave[pos++] = 0xc4;
    cave[pos++] = 0x04;
    cave[pos++] = 0x61;
    memcpy(cave + pos, chusan_stats_music_orig, sizeof(chusan_stats_music_orig));
    pos += sizeof(chusan_stats_music_orig);
    chusan_patch_write_jmp(cave + pos, target + sizeof(chusan_stats_music_aob), 5);
    pos += 5;
    *cave_used = pos;

    return true;
}

static void chusan_stats_install_hooks(void)
{
    chusan_stats_score_hook_def.name = "play-stats score";
    chusan_stats_score_hook_def.pattern = chusan_stats_score_aob;
    chusan_stats_score_hook_def.mask = NULL;
    chusan_stats_score_hook_def.pattern_len = sizeof(chusan_stats_score_aob);
    chusan_stats_score_hook_def.patch_len = sizeof(chusan_stats_score_aob);
    chusan_stats_score_hook_def.cave = chusan_stats_score_cave;
    chusan_stats_score_hook_def.cave_len = sizeof(chusan_stats_score_cave);
    chusan_stats_score_hook_def.build_cave = chusan_stats_build_score_cave;

    chusan_stats_music_hook_def.name = "play-stats music";
    chusan_stats_music_hook_def.pattern = chusan_stats_music_aob;
    chusan_stats_music_hook_def.mask = NULL;
    chusan_stats_music_hook_def.pattern_len = sizeof(chusan_stats_music_aob);
    chusan_stats_music_hook_def.patch_len = sizeof(chusan_stats_music_aob);
    chusan_stats_music_hook_def.cave = chusan_stats_music_cave;
    chusan_stats_music_hook_def.cave_len = sizeof(chusan_stats_music_cave);
    chusan_stats_music_hook_def.build_cave = chusan_stats_build_music_cave;

    if (chusan_stats_config.install_score_hook) {
        chusan_patch_install_code_hook(&chusan_stats_score_hook_def);
    }

    if (chusan_stats_config.install_music_hook) {
        chusan_patch_install_code_hook(&chusan_stats_music_hook_def);
    }

    chusan_stats_score_hook = chusan_stats_score_hook_def.target;
    chusan_stats_music_hook = chusan_stats_music_hook_def.target;
    chusan_stats_score_hooked =
            chusan_stats_score_hook_def.status == CHUSAN_PATCH_APPLIED;
    chusan_stats_music_hooked =
            chusan_stats_music_hook_def.status == CHUSAN_PATCH_APPLIED;
}

static DWORD WINAPI chusan_stats_thread(void *)
{
    Sleep(1500);

    chusan_stats_load_config();

    if (!chusan_stats_config.enable) {
        chusan_stats_hooks_ready = true;
        return 0;
    }

    chusan_stats_load_music_db();
    chusan_stats_install_hooks();

    chusan_stats_hooks_ready = true;

    return 0;
}

static bool chusan_stats_get_score(int *score)
{
    uint8_t *ptr;

    ptr = (uint8_t *) chusan_stats_score_ptr;

    if (ptr == NULL || IsBadReadPtr(ptr + 0x18c, sizeof(int))) {
        return false;
    }

    *score = *(int *) (ptr + 0x18c);

    return true;
}

static void chusan_stats_draw_hook_status(struct chusan_code_hook *hook)
{
    if (hook == NULL) {
        return;
    }

    ImGui::Text("%s: %s", hook->name, chusan_patch_status_name(hook->status));
    ImGui::Text("  target: %p", hook->target);
    ImGui::Text("  patch len: %u, cave: %p (%u bytes)",
            (unsigned int) hook->patch_len,
            hook->cave,
            (unsigned int) hook->cave_len);

    if (hook->error[0] != '\0') {
        ImGui::TextWrapped("  error: %s", hook->error);
    }
}

static void chusan_play_stats_draw(void *)
{
    int music_id;
    int music_type;
    int score;
    std::map<int, chusan_music_info>::const_iterator music_it;

    music_id = chusan_stats_music_id;
    music_type = chusan_stats_music_type;

    ImGui::TextUnformatted("Play Stats");
    ImGui::Separator();
    ImGui::Text("Database: %s (%u songs)",
            chusan_stats_db_ready ? "Loaded" : "Loading",
            (unsigned int) chusan_stats_song_count);
    ImGui::Text("Config: %s",
            chusan_stats_config_ready
                ? (chusan_stats_config.enable ? "Enabled" : "Disabled")
                : "Loading");
    ImGui::Text("Hooks: score %s, music %s",
            chusan_patch_status_name(chusan_stats_score_hook_def.status),
            chusan_patch_status_name(chusan_stats_music_hook_def.status));
    ImGui::Separator();

    if (music_id <= 0) {
        ImGui::TextUnformatted("No song selected");
    } else {
        music_it = chusan_stats_music_db.find(music_id);

        if (music_it != chusan_stats_music_db.end()) {
            const chusan_music_info &music = music_it->second;
            std::map<int, chusan_music_level>::const_iterator level_it;

            ImGui::TextWrapped("%s", music.title.c_str());
            ImGui::Text("ID: %d  [%s]", music_id, chusan_stats_diff_name(music_type));

            level_it = music.levels.find(music_type);

            if (level_it != music.levels.end()) {
                const chusan_music_level &level = level_it->second;
                char constant[16];

                chusan_stats_format_constant(
                        constant,
                        sizeof(constant),
                        &level);
                ImGui::Text("Constant: %s", constant);
            } else {
                ImGui::TextUnformatted("Constant: --");
            }
        } else {
            ImGui::Text("ID: %d  [%s]  (not in DB)",
                    music_id,
                    chusan_stats_diff_name(music_type));
        }
    }

    if (chusan_stats_get_score(&score)) {
        ImGui::Text("Score: %d", score);
    } else {
        ImGui::TextUnformatted("Score: --");
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Music XML");
    ImGui::Separator();
    chusan_music_xml_draw(NULL);
}

static void chusan_patch_status_draw(void *)
{
    ImGui::Text("Patch pipeline: %s",
            chusan_stats_hooks_ready ? "Finished" : "Waiting");
    ImGui::Text("Config file: %s",
            chusan_stats_config_path_text[0] != '\0'
                ? chusan_stats_config_path_text
                : "(loading)");
    ImGui::Text("Score hook enabled: %s",
            chusan_stats_config_ready
                ? (chusan_stats_config.install_score_hook ? "yes" : "no")
                : "loading");
    ImGui::Text("Music hook enabled: %s",
            chusan_stats_config_ready
                ? (chusan_stats_config.install_music_hook ? "yes" : "no")
                : "loading");
    ImGui::Separator();
    chusan_stats_draw_hook_status(&chusan_stats_score_hook_def);
    ImGui::Separator();
    chusan_stats_draw_hook_status(&chusan_stats_music_hook_def);
}

static void chusan_music_xml_draw(void *)
{
    static int lookup_id = 159;
    std::map<int, chusan_music_info>::const_iterator music_it;

    ImGui::Text("Database: %s", chusan_stats_db_ready ? "Loaded" : "Loading");
    ImGui::TextWrapped("Config: %s",
            chusan_stats_config_path_text[0] != '\0'
                ? chusan_stats_config_path_text
                : "(loading)");

    if (chusan_stats_data_music_path[0] != '\0') {
        ImGui::TextWrapped("Music path: %s", chusan_stats_data_music_path);
    } else {
        ImGui::TextUnformatted("Music path: auto");
    }

    if (chusan_stats_option_root_path[0] != '\0') {
        ImGui::TextWrapped("Option root: %s", chusan_stats_option_root_path);
    } else {
        ImGui::TextUnformatted("Option root: auto");
    }

    ImGui::Text("Songs: %u", (unsigned int) chusan_stats_song_count);
    ImGui::Text("Dirs: %u  XML: %u loaded / %u seen / %u failed",
            (unsigned int) chusan_stats_music_dirs_scanned,
            (unsigned int) chusan_stats_xml_files_loaded,
            (unsigned int) chusan_stats_xml_files_seen,
            (unsigned int) chusan_stats_xml_files_failed);

    if (chusan_stats_last_xml_path[0] != '\0') {
        ImGui::TextWrapped("Last XML: %s", chusan_stats_last_xml_path);
        ImGui::TextWrapped("Last XML status: %s", chusan_stats_last_xml_error);
    }

    ImGui::Separator();
    ImGui::Text("Current raw capture: id %d, %s",
            (int) chusan_stats_music_id,
            chusan_stats_diff_name((int) chusan_stats_music_type));

    ImGui::InputInt("Music ID", &lookup_id);
    music_it = chusan_stats_music_db.find(lookup_id);

    if (music_it == chusan_stats_music_db.end()) {
        ImGui::TextUnformatted("Not found in parsed XML database");
    } else {
        const chusan_music_info &music = music_it->second;

        ImGui::TextWrapped("%s", music.title.c_str());

        for (std::map<int, chusan_music_level>::const_iterator it = music.levels.begin();
                it != music.levels.end();
                ++it) {
            char constant[16];

            chusan_stats_format_constant(constant, sizeof(constant), &it->second);
            ImGui::Text("%s: %s", chusan_stats_diff_name(it->first), constant);
        }
    }
}

static const struct overlay_panel chusan_play_stats_panel = {
    "Chusan Play Stats",
    chusan_play_stats_draw,
    NULL,
    560.0f,
    420.0f,
    false,
};

static const struct overlay_panel chusan_patch_status_panel = {
    "Chusan Patch Status",
    chusan_patch_status_draw,
    NULL,
    460.0f,
    220.0f,
    false,
};

extern "C" void chusan_play_stats_init(void)
{
    HANDLE thread;

    thread = CreateThread(NULL, 0, chusan_stats_thread, NULL, 0, NULL);

    if (thread != NULL) {
        CloseHandle(thread);
    }
}

extern "C" void chusan_play_stats_register_panel(void)
{
    overlay_panel_register(&chusan_play_stats_panel);
    overlay_panel_register(&chusan_patch_status_panel);
}
