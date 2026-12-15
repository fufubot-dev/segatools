#include "touch-observer.h"

#include <string.h>

void touch_observer_clear(struct touch_observer_source *s, uint32_t flags)
{
    for (unsigned int i = 0; i < 32; i++) {
        if (s->pressed & ((uint32_t) 1 << i)) {
            s->ups[i]++;
        }
    }
    s->pressed = 0;
    memset(s->pressure, 0, sizeof(s->pressure));
    s->flags = flags;
    s->sequence++;
}

void touch_observer_update(
        struct touch_observer_source *s, const uint8_t *pressure,
        uint64_t now, uint64_t hardware_ms, uint32_t flags,
        uint8_t press, uint8_t release)
{
    if (!(s->flags & TOUCH_OBSERVER_CONNECTED)
            && (flags & TOUCH_OBSERVER_CONNECTED)) {
        s->generation++;
    }
    s->callback_ms = now;
    s->hardware_ms = hardware_ms;
    if (pressure == NULL || !(flags & TOUCH_OBSERVER_CONNECTED)
            || !(flags & TOUCH_OBSERVER_VALID)) {
        touch_observer_clear(s, flags & ~TOUCH_OBSERVER_VALID);
        return;
    }
    uint32_t next = 0;
    for (unsigned int i = 0; i < 32; i++) {
        uint32_t bit = (uint32_t) 1 << i;
        int held = s->pressed & bit;
        int down = held ? pressure[i] > release : pressure[i] >= press;
        if (down) next |= bit;
        if (down && !held) s->downs[i]++;
        if (!down && held) s->ups[i]++;
    }
    s->pressed = next;
    memcpy(s->pressure, pressure, sizeof(s->pressure));
    s->flags = flags;
    s->sequence++;
}

void touch_observer_expire(
        struct touch_observer_source *s, uint64_t now, uint32_t stale_ms)
{
    uint64_t last = s->flags & TOUCH_OBSERVER_HARDWARE_TIME
            ? s->hardware_ms : s->callback_ms;
    if ((s->flags & TOUCH_OBSERVER_VALID)
            && (now < last || now - last > stale_ms)) {
        touch_observer_clear(s,
                (s->flags & ~TOUCH_OBSERVER_VALID) | TOUCH_OBSERVER_EXPIRED);
    }
}
