// src/swipe.c - Thumby swipe engine for ZMK v0.3
// 4 physical keys -> 9 logical keys -> swipe paths
//
// Logical masks:
//   N=1 O=2 S=4 A=8 M=3 R=5 E=10 I=12 D=15
// Path example: N->D->A = <1 15 8>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define MAX_PATH 4
#define MAX_SWIPES 64
#define NUM_LOGICAL 9

// logical index: 0=N 1=M 2=O 3=R 4=D 5=E 6=S 7=I 8=A
static const uint8_t logical_mask[NUM_LOGICAL] = {1, 3, 2, 5, 15, 10, 4, 12, 8};

static int mask_to_logical(uint8_t mask) {
    for (int i = 0; i < NUM_LOGICAL; i++) {
        if (logical_mask[i] == mask) return i;
    }
    return -1;
}

struct swipe_def {
    uint8_t len;
    uint8_t path[MAX_PATH];
    struct zmk_behavior_binding binding; // e.g. &kp V, &tog 1
    struct zmk_behavior_binding shift_binding;
    struct zmk_behavior_binding num_binding;
};

struct behavior_swipe_config {
    int32_t swipe_interval_ms;
    int32_t tapping_term_ms;
    int32_t tap_dance_term_ms;
    int num_tap_bindings;
    struct zmk_behavior_binding tap_bindings[NUM_LOGICAL];
    int num_hold_bindings;
    struct zmk_behavior_binding hold_bindings[NUM_LOGICAL];
    int num_swipes;
    struct swipe_def swipes[MAX_SWIPES];
};

struct behavior_swipe_data {
    const struct device *dev;
    // chord tracking
    uint8_t pressed_mask;      // physical keys currently down (bits 0..3 = N O S A)
    uint8_t chord_mask;        // logical mask of current chord (1..15)
    bool chord_active;
    // path tracking
    uint8_t path[MAX_PATH];
    int path_len;
    uint8_t first_mask;
    int64_t press_time;
    bool hold_fired;
    bool in_swipe;
    // double-tap tracking
    uint8_t last_tap_mask;
    int64_t last_tap_time;
    struct k_timer swipe_timer;
    struct k_timer hold_timer;
    struct k_work_delayable emit_work;
    struct zmk_behavior_binding pending_binding;
    bool pending_is_press;
};

// ---- helpers ----

static void invoke_binding(struct behavior_swipe_data *data,
                           struct zmk_behavior_binding *b,
                           bool press) {
    struct zmk_behavior_binding_event event = {
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    if (press) {
        zmk_behavior_invoke_binding(b, event, true);
    } else {
        zmk_behavior_invoke_binding(b, event, false);
    }
}

// Tap = press + release with a tiny delay so HID sees it
static void emit_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct behavior_swipe_data *data =
        CONTAINER_OF(dwork, struct behavior_swipe_data, emit_work);
    if (data->pending_is_press) {
        invoke_binding(data, &data->pending_binding, true);
        data->pending_is_press = false;
        k_work_schedule(&data->emit_work, K_MSEC(10));
    } else {
        invoke_binding(data, &data->pending_binding, false);
    }
}

static void emit_tap(struct behavior_swipe_data *data,
                     struct zmk_behavior_binding *b) {
    data->pending_binding = *b;
    data->pending_is_press = true;
    k_work_schedule(&data->emit_work, K_NO_WAIT);
}

// ---- matching ----

static struct swipe_def *match_path(const struct behavior_swipe_config *cfg,
                                    uint8_t *path, int len) {
    // Longest match wins - caller already ensures len is final,
    // but we check exact len so [1,15,8] beats [1,15]
    for (int i = 0; i < cfg->num_swipes; i++) {
        struct swipe_def *s = (struct swipe_def *)&cfg->swipes[i];
        if (s->len != len) continue;
        bool ok = true;
        for (int j = 0; j < len; j++) {
            if (s->path[j] != path[j]) { ok = false; break; }
        }
        if (ok) return s;
    }
    return NULL;
}

// ---- timers ----

static void hold_timer_expiry(struct k_timer *timer) {
    struct behavior_swipe_data *data =
        CONTAINER_OF(timer, struct behavior_swipe_data, hold_timer);
    const struct device *dev = data->dev;
    const struct behavior_swipe_config *cfg = dev->config;

    // Held past tapping-term -> HOLD, cancel swipe
    if (data->chord_active && !data->hold_fired) {
        data->hold_fired = true;
        data->in_swipe = false;
        k_timer_stop(&data->swipe_timer);
        int idx = mask_to_logical(data->first_mask);
        if (idx >= 0 && idx < cfg->num_hold_bindings) {
            // Hold bindings are &kp N1 etc - press and keep pressed
            // until physical release. We press now, release on key-up.
            invoke_binding(data, (struct zmk_behavior_binding *)&cfg->hold_bindings[idx], true);
            // Remember which hold we pressed so release can release it
            data->pending_binding = cfg->hold_bindings[idx];
            data->pending_is_press = false; // marker: hold is down
        }
    }
}

static void swipe_timer_expiry(struct k_timer *timer) {
    struct behavior_swipe_data *data =
        CONTAINER_OF(timer, struct behavior_swipe_data, swipe_timer);
    const struct device *dev = data->dev;
    const struct behavior_swipe_config *cfg = dev->config;

    if (data->path_len == 0) return;

    // Double-tap check: path [X,X] is handled as a swipe in the table
    // (O->O = NUM toggle, D->D = 0). So we just match normally.
    struct swipe_def *s = match_path(cfg, data->path, data->path_len);
    if (s != NULL) {
        // Layer-aware: check active layer
        // Layer 1 = NUM, Layer 2 = SHIFT in our keymap
        uint8_t layer = zmk_keymap_layer_index_from_state(zmk_keymap_layer_state());
        struct zmk_behavior_binding *b = &s->binding;
        if (layer == 1) b = &s->num_binding;
        else if (layer == 2) b = &s->shift_binding;
        emit_tap(data, b);
    } else if (data->path_len == 1) {
        // No swipe matched, single chord = TAP
        int idx = mask_to_logical(data->path[0]);
        if (idx >= 0 && idx < cfg->num_tap_bindings) {
            emit_tap(data, (struct zmk_behavior_binding *)&cfg->tap_bindings[idx]);
        }
    }
    // else: unknown multi-chord path -> drop, no output
    data->path_len = 0;
    data->in_swipe = false;
}

// ---- behavior API ----

// This is called for EACH of the 4 physical keys, because all 4
// are bound to &swipe in the keymap. `event.position` tells us which one.
// Position order in overlay: 0=N, 1=O, 2=S, 3=A (your thumby.overlay order)
static int swipe_binding_pressed(struct zmk_behavior_binding *binding,
                                 struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding_device(binding);
    struct behavior_swipe_data *data = dev->data;
    const struct behavior_swipe_config *cfg = dev->config;

    int pos = event.position; // 0..3
    uint8_t bit = 1 << pos;   // N=1, O=2, S=4, A=8 in physical order

    if (!data->chord_active) {
        // Start of a new chord
        data->chord_active = true;
        data->pressed_mask = bit;
        data->chord_mask = bit;
        data->first_mask = bit;
        data->press_time = k_uptime_get();
        data->hold_fired = false;
        k_timer_start(&data->hold_timer, K_MSEC(cfg->tapping_term_ms), K_NO_WAIT);
    } else {
        // Another key went down while first is still held -> chord grows
        // e.g. N held, O goes down => chord becomes M (3)
        data->pressed_mask |= bit;
        data->chord_mask = data->pressed_mask; // physical mask == logical mask
        // Cancel hold if chord changed - hold is only for single key
        if (data->pressed_mask != data->first_mask) {
            k_timer_stop(&data->hold_timer);
        }
    }
    return 0;
}

static int swipe_binding_released(struct zmk_behavior_binding *binding,
                                  struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding_device(binding);
    struct behavior_swipe_data *data = dev->data;
    const struct behavior_swipe_config *cfg = dev->config;

    int pos = event.position;
    uint8_t bit = 1 << pos;

    data->pressed_mask &= ~bit;

    // If hold was fired, release the hold binding now
    if (data->hold_fired) {
        // Release whatever hold binding we pressed
        invoke_binding(data, &data->pending_binding, false);
        data->hold_fired = false;
        data->chord_active = false;
        data->pressed_mask = 0;
        data->path_len = 0;
        return 0;
    }

    // If other keys still held, chord not finished yet - wait
    if (data->pressed_mask != 0) {
        return 0;
    }

    // All keys released -> chord finished
    k_timer_stop(&data->hold_timer);
    data->chord_active = false;

    uint8_t finished_mask = data->chord_mask;

    // Append to path, start / restart swipe-interval timer
    if (data->path_len < MAX_PATH) {
        data->path[data->path_len++] = finished_mask;
    }
    data->in_swipe = true;
    k_timer_start(&data->swipe_timer, K_MSEC(cfg->swipe_interval_ms), K_NO_WAIT);
    return 0;
}

static const struct behavior_driver_api swipe_driver_api = {
    .binding_pressed = swipe_binding_pressed,
    .binding_released = swipe_binding_released,
};

// ---- init: parse DTS ----

static int swipe_init(const struct device *dev) {
    struct behavior_swipe_data *data = dev->data;
    data->dev = dev;
    k_timer_init(&data->swipe_timer, swipe_timer_expiry, NULL);
    k_timer_init(&data->hold_timer, hold_timer_expiry, NULL);
    k_work_init_delayable(&data->emit_work, emit_work_handler);
    data->path_len = 0;
    data->pressed_mask = 0;
    return 0;
}

#define SWIPE_INST(n)                                                                          \
    static struct behavior_swipe_data behavior_swipe_data_##n;                                  \
    static const struct behavior_swipe_config behavior_swipe_config_##n = {                     \
        .swipe_interval_ms = DT_INST_PROP(n, swipe_interval_ms),                               \
        .tapping_term_ms = DT_INST_PROP(n, tapping_term_ms),                                   \
        .tap_dance_term_ms = DT_INST_PROP(n, tap_dance_term_ms),                               \
        /* tap/hold bindings are filled from DTS phandle-arrays below */                       \
        /* swipe defs are filled at build time by the generator - see note */                 \
    };                                                                                          \
    BEHAVIOR_DT_INST_DEFINE(n, swipe_init, NULL, &behavior_swipe_data_##n,                      \
                            &behavior_swipe_config_##n, POST_KERNEL,                          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &swipe_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SWIPE_INST)
