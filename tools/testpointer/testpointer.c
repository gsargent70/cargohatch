// A pointer for the test desktop (tools/testdesk), which has no real
// input devices: one virtual pointer, kept for as long as this runs, moved
// and clicked by commands read one per line from standard input:
//   move X Y          to X, Y on the screen
//   press [left|right|middle|back|forward]
//   release [button]
//   click [button]    press and release
//   wheel N           N notches; up is positive
//   sleep MS
// Moves are made in steps, so programs see a drag as one.
#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

static struct zwlr_virtual_pointer_manager_v1 *manager;
static struct wl_seat *seat;
static int width = 1920, height = 1080;
static int cx, cy;

static void mode(void *data, struct wl_output *output, uint32_t flags, int32_t w, int32_t h, int32_t refresh) {
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        width = w;
        height = h;
    }
}
static void geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t s,
                     const char *make, const char *model, int32_t t) {}
static void done(void *d, struct wl_output *o) {}
static void scale(void *d, struct wl_output *o, int32_t f) {}
static const struct wl_output_listener output_listener = {geometry, mode, done, scale};

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
    if (strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name) == 0)
        manager = wl_registry_bind(registry, name, &zwlr_virtual_pointer_manager_v1_interface, 1);
    else if (strcmp(interface, wl_seat_interface.name) == 0 && !seat)
        seat = wl_registry_bind(registry, name, &wl_seat_interface, 1);
    else if (strcmp(interface, wl_output_interface.name) == 0) {
        struct wl_output *output = wl_registry_bind(registry, name, &wl_output_interface, 1);
        wl_output_add_listener(output, &output_listener, NULL);
    }
}
static void global_remove(void *data, struct wl_registry *registry, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static uint32_t now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static uint32_t button_code(const char *name) {
    if (!name || !*name || strcmp(name, "left") == 0)
        return BTN_LEFT;
    if (strcmp(name, "right") == 0)
        return BTN_RIGHT;
    if (strcmp(name, "middle") == 0)
        return BTN_MIDDLE;
    if (strcmp(name, "back") == 0)
        return BTN_SIDE;
    if (strcmp(name, "forward") == 0)
        return BTN_EXTRA;
    return BTN_LEFT;
}

int main(void) {
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) {
        fprintf(stderr, "No Wayland display.\n");
        return 1;
    }
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, NULL);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);
    if (!manager) {
        fprintf(stderr, "The compositor has no virtual pointers.\n");
        return 1;
    }
    struct zwlr_virtual_pointer_v1 *pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(manager, seat);
    wl_display_roundtrip(display);
    setvbuf(stdout, NULL, _IOLBF, 0);
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        char what[32] = "", arg[32] = "";
        int x = 0, y = 0;
        if (sscanf(line, "%31s", what) != 1)
            continue;
        if (strcmp(what, "move") == 0 && sscanf(line, "%*s %d %d", &x, &y) == 2) {
            // In steps of about 10 pixels, as a hand would.
            int steps = abs(x - cx) > abs(y - cy) ? abs(x - cx) / 10 : abs(y - cy) / 10;
            if (steps < 1)
                steps = 1;
            for (int i = 1; i <= steps; ++i) {
                int px = cx + (x - cx) * i / steps, py = cy + (y - cy) * i / steps;
                zwlr_virtual_pointer_v1_motion_absolute(pointer, now(), px, py, width, height);
                zwlr_virtual_pointer_v1_frame(pointer);
                wl_display_flush(display);
                usleep(8000);
            }
            cx = x;
            cy = y;
        } else if (strcmp(what, "press") == 0 || strcmp(what, "release") == 0 || strcmp(what, "click") == 0) {
            sscanf(line, "%*s %31s", arg);
            uint32_t code = button_code(arg);
            if (strcmp(what, "release") != 0) {
                zwlr_virtual_pointer_v1_button(pointer, now(), code, WL_POINTER_BUTTON_STATE_PRESSED);
                zwlr_virtual_pointer_v1_frame(pointer);
            }
            if (strcmp(what, "click") == 0) {
                wl_display_flush(display);
                usleep(30000);
            }
            if (strcmp(what, "press") != 0) {
                zwlr_virtual_pointer_v1_button(pointer, now(), code, WL_POINTER_BUTTON_STATE_RELEASED);
                zwlr_virtual_pointer_v1_frame(pointer);
            }
        } else if (strcmp(what, "wheel") == 0 && sscanf(line, "%*s %d", &x) == 1) {
            zwlr_virtual_pointer_v1_axis_source(pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
            zwlr_virtual_pointer_v1_axis_discrete(pointer, now(), WL_POINTER_AXIS_VERTICAL_SCROLL,
                                                  wl_fixed_from_int(-15 * x), -x);
            zwlr_virtual_pointer_v1_frame(pointer);
        } else if (strcmp(what, "sleep") == 0 && sscanf(line, "%*s %d", &x) == 1) {
            wl_display_flush(display);
            usleep(x * 1000);
        } else {
            fprintf(stderr, "Unknown: %s", line);
            continue;
        }
        wl_display_roundtrip(display);
        printf("ok %s\n", what);
    }
    zwlr_virtual_pointer_v1_destroy(pointer);
    wl_display_roundtrip(display);
    return 0;
}
