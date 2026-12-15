#include "util/touch-observer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    struct touch_observer_source s = {0};
    uint8_t pressure[32] = {0};
    uint32_t flags = TOUCH_OBSERVER_CONNECTED | TOUCH_OBSERVER_VALID |
            TOUCH_OBSERVER_HARDWARE_TIME | TOUCH_OBSERVER_NATIVE_SOURCE;

    /* All 32 cells, including bit 31, preserve input ABI order and hysteresis. */
    for (unsigned int i = 0; i < 32; i++) {
        memset(pressure, 0, sizeof(pressure));
        pressure[i] = 20;
        touch_observer_update(&s, pressure, 1000 + i, 1000 + i, flags, 20, 10);
        assert(s.pressed == ((uint32_t) 1 << i));
        pressure[i] = 11;
        touch_observer_update(&s, pressure, 1000 + i, 1000 + i, flags, 20, 10);
        assert(s.pressed == ((uint32_t) 1 << i));
        pressure[i] = 10;
        touch_observer_update(&s, pressure, 1000 + i, 1000 + i, flags, 20, 10);
        assert(s.pressed == 0 && s.downs[i] == 1 && s.ups[i] == 1);
    }
    assert(s.generation == 1);

    /* A quick pulse survives coalescing as two cumulative counters. */
    pressure[31] = 255;
    touch_observer_update(&s, pressure, 2000, 2000, flags, 20, 10);
    pressure[31] = 0;
    touch_observer_update(&s, pressure, 2001, 2001, flags, 20, 10);
    assert(s.pressed == 0 && s.downs[31] == 2 && s.ups[31] == 2);

    pressure[0] = 80;
    touch_observer_update(&s, pressure, 3000, 3000, flags, 20, 10);
    touch_observer_expire(&s, 3250, 250);
    assert(s.pressed == 1);
    touch_observer_expire(&s, 3251, 250);
    assert(s.pressed == 0 && (s.flags & TOUCH_OBSERVER_EXPIRED));
    assert(!(s.flags & TOUCH_OBSERVER_VALID) && s.ups[0] == 2);
    /* Recent callback cannot refresh an old hardware timestamp. */
    touch_observer_update(&s, pressure, 4000, 3000, flags, 20, 10);
    touch_observer_expire(&s, 4000, 250);
    assert(s.pressed == 0);
    /* Unknown leaf freshness is explicitly callback-based, never hardware. */
    touch_observer_update(&s, pressure, 5000, 0, flags & ~TOUCH_OBSERVER_HARDWARE_TIME, 20, 10);
    touch_observer_expire(&s, 5251, 250);
    assert(s.pressed == 0 && !(s.flags & TOUCH_OBSERVER_HARDWARE_TIME));

    touch_observer_update(&s, pressure, 6000, 6000, flags, 20, 10);
    touch_observer_update(&s, NULL, 6001, 0, TOUCH_OBSERVER_NATIVE_SOURCE, 20, 10);
    assert(s.pressed == 0 && s.pressure[0] == 0 && !(s.flags & TOUCH_OBSERVER_CONNECTED));
    touch_observer_update(&s, pressure, 6002, 6002, flags, 20, 10);
    assert(s.generation == 2 && s.pressed == 1);
    touch_observer_expire(&s, 500, 250); /* Clock rollback also fails closed. */
    assert(s.pressed == 0);

    if (argc == 2) {
        struct touch_observer_frame frame = {0};
        memcpy(frame.magic, "CHUTCH1", 8);
        frame.schema = 1; frame.size = sizeof(frame); frame.source_count = 1;
        frame.pid = 1234; frame.instance = 42; frame.sequence = 9;
        frame.published_ms = 6500; frame.enabled = 1;
        frame.sources[0] = s;
        snprintf(frame.sources[0].name, 64, "nativepassthrough.dll");
        FILE *file = fopen(argv[1], "wb");
        assert(file != NULL);
        assert(fwrite(&frame, sizeof(frame), 1, file) == 1);
        assert(fclose(file) == 0);
    }
    puts("touch observer C state: PASS (32 cells, hysteresis, pulse, expiry, replay, disconnect, epoch, clock rollback)");
    return 0;
}
