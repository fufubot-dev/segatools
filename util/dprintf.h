#pragma once

#include <stdarg.h>
#include <stddef.h>

#ifdef __GNUC__
#define DPRINTF_CHK __attribute__(( format(printf, 1, 2) ))
#else
#define DPRINTF_CHK
#endif

#ifdef __cplusplus
extern "C" {
#endif

void dprintf(const char *fmt, ...) DPRINTF_CHK;
void dprintfv(const char *fmt, va_list ap);
void dwprintf(const wchar_t *fmt, ...);
void dwprintfv(const wchar_t *fmt, va_list ap);

typedef void (*dprintf_hook_fn)(const char *line, void *ctx);

void dprintf_register_hook(dprintf_hook_fn hook, void *ctx);
void dprintf_hook_invoke(const char *line);

#ifdef __cplusplus
}
#endif
