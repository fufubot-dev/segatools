#include <windows.h>

#include "util/dprintf.h"

static LONG dprintf_hook_lock_init;
static CRITICAL_SECTION dprintf_hook_lock;
static dprintf_hook_fn dprintf_hook_callback;
static void *dprintf_hook_callback_ctx;

static void dprintf_hook_ensure_init(void)
{
    LONG init;

    do {
        init = InterlockedCompareExchange(&dprintf_hook_lock_init, 0, 1);

        if (init == 0) {
            InitializeCriticalSection(&dprintf_hook_lock);
            dprintf_hook_lock_init = -1;
            init = -1;
        }
    } while (init >= 0);
}

void dprintf_hook_invoke(const char *line)
{
    dprintf_hook_fn fn;
    void *ctx;

    dprintf_hook_ensure_init();

    EnterCriticalSection(&dprintf_hook_lock);
    fn = dprintf_hook_callback;
    ctx = dprintf_hook_callback_ctx;
    LeaveCriticalSection(&dprintf_hook_lock);

    if (fn != NULL) {
        fn(line, ctx);
    }
}

void dprintf_register_hook(dprintf_hook_fn hook, void *ctx)
{
    dprintf_hook_ensure_init();

    EnterCriticalSection(&dprintf_hook_lock);
    dprintf_hook_callback = hook;
    dprintf_hook_callback_ctx = ctx;
    LeaveCriticalSection(&dprintf_hook_lock);
}
