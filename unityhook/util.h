#pragma once

#include <windows.h>

static inline wchar_t *widen(const char *str) {
    if (str == NULL) {
        return NULL;
    }

    const int reqsz = MultiByteToWideChar(CP_UTF8, 0, str, -1, NULL, 0);
    if (reqsz <= 0) {
        return NULL;
    }

    wchar_t *result = (wchar_t *) malloc((size_t) reqsz * sizeof(wchar_t));
    if (result == NULL) {
        return NULL;
    }

    MultiByteToWideChar(CP_UTF8, 0, str, -1, result, reqsz);
    return result;
}

static inline char *narrow(const wchar_t *str) {
    if (str == NULL) {
        return NULL;
    }

    const int reqsz = WideCharToMultiByte(CP_UTF8, 0, str, -1, NULL, 0, NULL, NULL);
    if (reqsz <= 0) {
        return NULL;
    }

    char *result = (char *) malloc((size_t) reqsz * sizeof(char));
    if (result == NULL) {
        return NULL;
    }

    WideCharToMultiByte(CP_UTF8, 0, str, -1, result, reqsz, NULL, NULL);
    return result;
}

