#define DT_DRV_COMPAT zmk_behavior_swipe

#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>

LOG_MODULE_REGISTER(thumby_swipe, CONFIG_ZMK_LOG_LEVEL);

#define NUM_PHYSICAL_KEYS 4
#define NUM_LOGICAL_KEYS 9
#define MAX_PATH_LENGTH 16
#define OUTPUT_TAP_MS 10

#define N_PHYS BIT(0)
#define O_PHYS BIT(1)
#define S_PHYS BIT(2)
#define A_PHYS BIT(3)

#define N_MASK N_PHYS
#define M_MASK (N_PHYS | O_PHYS)
#define O_MASK O_PHYS
#define R_MASK (N_PHYS | S_PHYS)
#define D_MASK (N_PHYS | O_PHYS | S_PHYS | A_PHYS)
#define E_MASK (O_PHYS | A_PHYS)
#define S_MASK S_PHYS
#define I_MASK (S_PHYS | A_PHYS)
#define A_MASK A_PHYS

#define LOGICAL_N 0
#define LOGICAL_M 1
#define LOGICAL_O 2
#define LOGICAL_R 3
#define LOGICAL_D 4
#define LOGICAL_E 5
#define LOGICAL_S 6
#define LOGICAL_I 7
#define LOGICAL_A 8

static const uint8_t logical_masks[NUM_LOGICAL_KEYS] = {
    N_MASK, M_MASK, O_MASK, R_MASK, D_MASK,
    E_MASK, S_MASK, I_MASK, A_MASK,
};

struct swipe_def {
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    struct zmk_behavior_binding base;
    struct zmk_behavior_binding shifted;
    struct zmk_behavior_binding numeric;
    struct zmk_behavior_binding hold;
    bool has_hold;
};

struct swipe_config {
    uint32_t hold_timeout_ms;
    uint32_t debounce_ms;
    const struct swipe_def *swipes;
    uint16_t swipe_count;
};

struct swipe_data {
    const struct device *dev;
    uint8_t pressed_mask;
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    bool output_active;
    bool output_hold;
    struct zmk_behavior_binding output;
    struct zmk_behavior_binding_event output_event;
    bool shift_oneshot;
    bool shift_locked;
    bool hold_fired;
    struct k_timer hold_timer;
    struct k_work_delayable transition_work;
    struct k_work_delayable tap_release_work;
};

static void release_output(struct swipe_data *data) {
    if (!data->output_active) return;
    k_work_cancel_delayable(&data->tap_release_work);
    zmk_behavior_invoke_binding(&data->output, data->output_event, false);
    data->output_active = false;
    data->output_hold = false;
}

static void press_output(struct swipe_data *data, const struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event, bool hold) {
    release_output(data);
    data->output = *binding;
    data->output_event = event;
    zmk_behavior_invoke_binding(&data->output, data->output_event, true);
    data->output_active = true;
    data->output_hold = hold;
    if (!hold) k_work_schedule(&data->tap_release_work, K_MSEC(OUTPUT_TAP_MS));
}

static void tap_release_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct swipe_data *data = CONTAINER_OF(dwork, struct swipe_data, tap_release_work);
    release_output(data);
}

static int logical_index(uint8_t mask) {
    for (int i = 0; i < NUM_LOGICAL_KEYS; i++) {
        if (logical_masks[i] == mask) return i;
    }
    return -1;
}

static void reset_path(struct swipe_data *data) {
    data->path_len = 0;
}

static void append_position(struct swipe_data *data, uint8_t mask) {
    int index = logical_index(mask);
    if (index < 0) {
        LOG_WRN("Invalid logical mask: %u", mask);
        return;
    }
    if (data->path_len > 0 && data->path[data->path_len - 1] == index) return;
    if (data->path_len >= MAX_PATH_LENGTH) {
        LOG_WRN("Gesture path overflow");
        return;
    }
    data->path[data->path_len++] = index;
    LOG_DBG("Path append: logical=%d mask=%u length=%u", index, mask, data->path_len);
}

static const struct swipe_def *match_path(const struct swipe_config *cfg, const uint8_t *path, uint8_t path_len) {
    for (int i = 0; i < cfg->swipe_count; i++) {
        const struct swipe_def *swipe = &cfg->swipes[i];
        if (swipe->path_len != path_len) continue;
        if (memcmp(swipe->path, path, path_len) == 0) return swipe;
    }
    return NULL;
}

static void return_to_base(struct swipe_data *data) {
    zmk_keymap_layer_deactivate(1);
    zmk_keymap_layer_deactivate(2);
    data->shift_oneshot = false;
    data->shift_locked = false;
}

static void consume_oneshot_shift(struct swipe_data *data) {
    if (!data->shift_oneshot || data->shift_locked) return;
    zmk_keymap_layer_deactivate(2);
    data->shift_oneshot = false;
}

static bool process_system_gesture(struct swipe_data *data) {
    const uint8_t *p = data->path;
    const uint8_t len = data->path_len;

    if (len == 5 && p[0] == LOGICAL_M && p[1] == LOGICAL_D && p[2] == LOGICAL_I && p[3] == LOGICAL_D && p[4] == LOGICAL_M) {
        zmk_keymap_layer_activate(1);
        zmk_keymap_layer_deactivate(2);
        data->shift_oneshot = false;
        data->shift_locked = false;
        LOG_INF("Entered Number layer");
        return true;
    }

    if (len == 5 && p[0] == LOGICAL_I && p[1] == LOGICAL_D && p[2] == LOGICAL_M && p[3] == LOGICAL_D && p[4] == LOGICAL_I) {
        return_to_base(data);
        LOG_INF("Returned to Base layer");
        return true;
    }

    if (len == 2 && p[0] == LOGICAL_E && p[1] == LOGICAL_O) {
        if (data->shift_locked) return true;
        zmk_keymap_layer_activate(2);
        if (data->shift_oneshot) {
            data->shift_oneshot = false;
            data->shift_locked = true;
            LOG_INF("Shift locked");
        } else {
            data->shift_oneshot = true;
            LOG_INF("Sticky Shift activated");
        }
        return true;
    }

    return false;
}

static const struct zmk_behavior_binding *get_output(struct swipe_data *data, const struct swipe_def *swipe) {
    if (zmk_keymap_layer_active(1)) return &swipe->numeric;
    if (zmk_keymap_layer_active(2)) return &swipe->shifted;
    return &swipe->base;
}

static void resolve_gesture(struct swipe_data *data) {
    const struct swipe_config *cfg = data->dev->config;
    if (data->path_len == 0) return;
    LOG_INF("Resolving gesture, length=%u", data->path_len);
    if (process_system_gesture(data)) {
        reset_path(data);
        return;
    }
    const struct swipe_def *swipe = match_path(cfg, data->path, data->path_len);
    if (!swipe) {
        LOG_INF("Gesture not found");
        if (data->shift_oneshot && !data->shift_locked) return_to_base(data);
        reset_path(data);
        return;
    }
    const struct zmk_behavior_binding *output = get_output(data, swipe);
    struct zmk_behavior_binding_event event = {
        .layer = zmk_keymap_highest_layer_active(),
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    if (output->behavior_dev != NULL) press_output(data, output, event, false);
    consume_oneshot_shift(data);
    reset_path(data);
}

static void hold_timer_handler(struct k_timer *timer) {
    struct swipe_data *data = CONTAINER_OF(timer, struct swipe_data, hold_timer);
    if (data->pressed_mask == 0 || data->hold_fired || data->path_len == 0) return;
    const struct swipe_config *cfg = data->dev->config;
    const struct swipe_def *swipe = match_path(cfg, data->path, data->path_len);
    if (!swipe || !swipe->has_hold) return;
    LOG_INF("Hold timeout fired");
    data->hold_fired = true;
    struct zmk_behavior_binding_event event = {
        .layer = zmk_keymap_highest_layer_active(),
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    press_output(data, &swipe->hold, event, true);
    reset_path(data);
}

static void transition_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct swipe_data *data = CONTAINER_OF(dwork, struct swipe_data, transition_work);

    LOG_DBG("Transition: mask=%u path_len=%u", data->pressed_mask, data->path_len);

    if (data->pressed_mask != 0) {
        append_position(data, data->pressed_mask);
        return;
    }

    k_timer_stop(&data->hold_timer);

    if (data->hold_fired) {
        if (data->output_active && data->output_hold) release_output(data);
        data->hold_fired = false;
        reset_path(data);
        return;
    }

    resolve_gesture(data);
}

static int swipe_pressed(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (!dev) return -ENODEV;
    struct swipe_data *data = dev->data;
    const struct swipe_config *cfg = dev->config;
    if (event.position >= NUM_PHYSICAL_KEYS) return -EINVAL;
    uint8_t previous_mask = data->pressed_mask;
    if (previous_mask == 0) {
        if (data->output_active && data->output_hold) release_output(data);
        if (!data->hold_fired) k_timer_start(&data->hold_timer, K_MSEC(cfg->hold_timeout_ms), K_NO_WAIT);
    }
    data->pressed_mask |= BIT(event.position);
    LOG_DBG("Pressed: position=%u mask=%u", event.position, data->pressed_mask);
    k_work_reschedule(&data->transition_work, K_MSEC(cfg->debounce_ms));
    return ZMK_BEHAVIOR_OPAQUE;
}

static int swipe_released(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (!dev) return -ENODEV;
    struct swipe_data *data = dev->data;
    const struct swipe_config *cfg = dev->config;
    if (event.position >= NUM_PHYSICAL_KEYS) return -EINVAL;
    data->pressed_mask &= ~BIT(event.position);
    LOG_DBG("Released: position=%u mask=%u", event.position, data->pressed_mask);
    k_work_reschedule(&data->transition_work, K_MSEC(cfg->debounce_ms));
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api swipe_api = {
    .binding_pressed = swipe_pressed,
    .binding_released = swipe_released,
};

static int swipe_init(const struct device *dev) {
    struct swipe_data *data = dev->data;
    LOG_INF("Thumby Swipe initialized");
    data->dev = dev;
    data->pressed_mask = 0;
    data->path_len = 0;
    data->output_active = false;
    data->output_hold = false;
    data->shift_oneshot = false;
    data->shift_locked = false;
    data->hold_fired = false;
    k_timer_init(&data->hold_timer, hold_timer_handler, NULL);
    k_work_init_delayable(&data->transition_work, transition_handler);
    k_work_init_delayable(&data->tap_release_work, tap_release_handler);
    return 0;
}

#define SWIPE_PARAM1(node, prop) \
    COND_CODE_1(DT_PHA_HAS_CELL(node, prop, param1), \
        (DT_PHA_BY_IDX(node, prop, 0, param1)), \
        (0))

#define SWIPE_BINDING(node, prop) { \
    .behavior_dev = DEVICE_DT_NAME(DT_PHANDLE_BY_IDX(node, prop, 0)), \
    .param1 = SWIPE_PARAM1(node, prop), \
    .param2 = 0, \
}

#define SWIPE_PATH_ENTRY(node_id, prop, idx) \
    DT_PROP_BY_IDX(node_id, prop, idx),

#define SWIPE_HOLD_FIELD(node) \
    COND_CODE_1(DT_NODE_HAS_PROP(node, hold), \
        (.hold = SWIPE_BINDING(node, hold), .has_hold = true,), \
        ())

#define SWIPE_ENTRY(node) { \
    .path_len = DT_PROP_LEN(node, path), \
    .path = { DT_FOREACH_PROP_ELEM(node, path, SWIPE_PATH_ENTRY) }, \
    .base = SWIPE_BINDING(node, base), \
    .shifted = SWIPE_BINDING(node, shifted), \
    .numeric = SWIPE_BINDING(node, numeric), \
    SWIPE_HOLD_FIELD(node) \
},

#define SWIPE_INST(n) \
    static const struct swipe_def swipes_##n[] = { \
        DT_FOREACH_CHILD(DT_DRV_INST(n), SWIPE_ENTRY) \
    }; \
    static struct swipe_data data_##n; \
    static const struct swipe_config config_##n = { \
        .hold_timeout_ms = DT_INST_PROP(n, hold_timeout_ms), \
        .debounce_ms = DT_INST_PROP(n, transition_debounce_ms), \
        .swipes = swipes_##n, \
        .swipe_count = ARRAY_SIZE(swipes_##n), \
    }; \
    BEHAVIOR_DT_INST_DEFINE(n, swipe_init, NULL, &data_##n, &config_##n, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &swipe_api);

DT_INST_FOREACH_STATUS_OKAY(SWIPE_INST)
