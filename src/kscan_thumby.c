#define DT_DRV_COMPAT thumby_kscan_gesture

#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/kscan.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>
#include <thumby-keys.h>

LOG_MODULE_REGISTER(kscan_thumby, CONFIG_ZMK_LOG_LEVEL);

#define NUM_PHYSICAL_KEYS 4
#define NUM_LOGICAL_KEYS 9
#define MAX_PATH_LENGTH 16

struct gesture_def {
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    uint8_t key_id;
};

struct custom_gesture_def {
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    struct zmk_behavior_binding binding;
};

struct kscan_thumby_config {
    struct gpio_dt_spec inputs[NUM_PHYSICAL_KEYS];
    uint32_t transition_debounce_ms;
    uint32_t gesture_hold_timeout_ms;
    uint32_t scan_interval_ms;
    const struct gesture_def *gestures;
    uint16_t gesture_count;
    const struct custom_gesture_def *custom_gestures;
    uint16_t custom_gesture_count;
    const uint8_t *direct_layers;
    uint8_t direct_layer_count;
};

enum output_type {
    OUTPUT_NONE,
    OUTPUT_DEFAULT,
    OUTPUT_CUSTOM,
};

enum scanner_mode {
    SCANNER_GESTURE,
    SCANNER_DIRECT,
};

struct kscan_thumby_data {
    const struct device *dev;
    uint8_t raw_mask;
    uint8_t stable_mask;
    uint8_t pending_mask;
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    bool enabled;
    bool output_active;
    enum output_type output_type;
    struct zmk_behavior_binding output;
    struct zmk_behavior_binding_event output_event;
    kscan_callback_t callback;
    struct k_work_delayable scan_work;
    struct k_work_delayable transition_work;
    struct k_work_delayable hold_work;
    enum scanner_mode mode;
    bool direct_pending;
    bool ignore_until_release;
};

#define PATH_ENTRY(node, prop, idx) \
    DT_PROP_BY_IDX(node, prop, idx),

#define DIRECT_LAYER_ENTRY(node, prop, idx) \
    DT_PROP_BY_IDX(node, prop, idx),

#define DEFAULT_GESTURE_ENTRY(node) { \
    .path_len = DT_PROP_LEN(node, path), \
    .path = { \
        DT_FOREACH_PROP_ELEM(node, path, PATH_ENTRY) \
    }, \
    .key_id = DT_PROP(node, key_id), \
},

#define CUSTOM_GESTURE_ENTRY(node) { \
    .path_len = DT_PROP_LEN(node, path), \
    .path = { \
        DT_FOREACH_PROP_ELEM(node, path, PATH_ENTRY) \
    }, \
    .binding = ZMK_KEYMAP_EXTRACT_BINDING(0, node), \
},

static const uint8_t logical_masks[NUM_LOGICAL_KEYS] = {
    [TOP_LEFT_KEY] = BIT(TOP_LEFT_SWITCH),
    [TOP_KEY] = BIT(TOP_LEFT_SWITCH) | BIT(TOP_RIGHT_SWITCH),
    [TOP_RIGHT_KEY] = BIT(TOP_RIGHT_SWITCH),
    [LEFT_KEY] = BIT(TOP_LEFT_SWITCH) | BIT(BOTTOM_LEFT_SWITCH),
    [CENTER_KEY] = BIT(TOP_LEFT_SWITCH) | BIT(TOP_RIGHT_SWITCH) |
                   BIT(BOTTOM_LEFT_SWITCH) | BIT(BOTTOM_RIGHT_SWITCH),
    [RIGHT_KEY] = BIT(TOP_RIGHT_SWITCH) | BIT(BOTTOM_RIGHT_SWITCH),
    [BOTTOM_LEFT_KEY] = BIT(BOTTOM_LEFT_SWITCH),
    [BOTTOM_KEY] = BIT(BOTTOM_LEFT_SWITCH) | BIT(BOTTOM_RIGHT_SWITCH),
    [BOTTOM_RIGHT_KEY] = BIT(BOTTOM_RIGHT_SWITCH),
};

static int position_from_mask(uint8_t mask) {
    for (int i = 0; i < NUM_LOGICAL_KEYS; i++) {
        if (logical_masks[i] == mask) {
            return i;
        }
    }
    return -1;
}

static bool is_direct_layer(const struct kscan_thumby_config *cfg, uint8_t layer) {
    for (int i = 0; i < cfg->direct_layer_count; i++) {
        if (cfg->direct_layers[i] == layer) {
            return true;
        }
    }
    return false;
}

static void reset_path(struct kscan_thumby_data *data) {
    data->path_len = 0;
}

static void append_position(struct kscan_thumby_data *data, uint8_t position) {
    if (position >= NUM_LOGICAL_KEYS) {
        return;
    }
    if (data->path_len > 0 &&
        data->path[data->path_len - 1] == position) {
        return;
    }
    if (data->path_len >= MAX_PATH_LENGTH) {
        LOG_WRN("Gesture path overflow");
        return;
    }
    data->path[data->path_len++] = position;
}

static const struct gesture_def *match_default_gesture(
    const struct kscan_thumby_config *cfg,
    const uint8_t *path,
    uint8_t path_len
) {
    for (int i = 0; i < cfg->gesture_count; i++) {
        const struct gesture_def *gesture = &cfg->gestures[i];
        if (gesture->path_len == path_len &&
            memcmp(gesture->path, path, path_len) == 0) {
            return gesture;
        }
    }
    return NULL;
}

static const struct custom_gesture_def *match_custom_gesture(
    const struct kscan_thumby_config *cfg,
    const uint8_t *path,
    uint8_t path_len,
    uint16_t *index
) {
    for (int i = 0; i < cfg->custom_gesture_count; i++) {
        const struct custom_gesture_def *gesture =
            &cfg->custom_gestures[i];
        if (gesture->path_len == path_len &&
            memcmp(gesture->path, path, path_len) == 0) {
            *index = i;
            return gesture;
        }
    }
    return NULL;
}

static void release_output(struct kscan_thumby_data *data) {
    if (!data->output_active) {
        return;
    }
    if (data->output_type == OUTPUT_DEFAULT) {
        if (data->callback) {
            data->callback(
                data->dev,
                0,
                data->output_event.position,
                false
            );
        }
    } else if (data->output_type == OUTPUT_CUSTOM) {
        zmk_behavior_invoke_binding(
            &data->output,
            data->output_event,
            false
        );
    }
    data->output_active = false;
    data->output_type = OUTPUT_NONE;
}

static void release_direct_keys(struct kscan_thumby_data *data) {
    if (data->callback) {
        for (int i = 0; i < NUM_PHYSICAL_KEYS; i++) {
            if (data->stable_mask & BIT(i)) {
                data->callback(data->dev, 0, i, false);
            }
        }
    }
    data->stable_mask = 0;
    data->pending_mask = 0;
    data->direct_pending = false;
}

static void emit_default(
    struct kscan_thumby_data *data,
    uint8_t key_id,
    bool keep_pressed
) {
    release_output(data);
    if (!data->callback) {
        return;
    }
    struct zmk_behavior_binding_event event = {
        .layer = zmk_keymap_highest_layer_active(),
        .position = key_id,
        .timestamp = k_uptime_get(),
    };
    data->output_event = event;
    data->output_type = OUTPUT_DEFAULT;
    data->callback(data->dev, 0, key_id, true);
    data->output_active = true;
    if (!keep_pressed) {
        release_output(data);
    }
}

static void emit_custom(
    struct kscan_thumby_data *data,
    const struct custom_gesture_def *gesture,
    uint16_t index,
    bool keep_pressed
) {
    release_output(data);
    struct zmk_behavior_binding_event event = {
        .layer = zmk_keymap_highest_layer_active(),
        .position = THUMBY_GESTURE_COUNT + index,
        .timestamp = k_uptime_get(),
    };
    int ret = zmk_behavior_invoke_binding(
        &gesture->binding,
        event,
        true
    );
    if (ret < 0) {
        LOG_ERR("Failed to invoke custom gesture: %d", ret);
        return;
    }
    data->output = gesture->binding;
    data->output_event = event;
    data->output_type = OUTPUT_CUSTOM;
    data->output_active = true;
    if (!keep_pressed) {
        release_output(data);
    }
}

static void resolve_gesture(
    struct kscan_thumby_data *data,
    bool keep_pressed
) {
    const struct kscan_thumby_config *cfg = data->dev->config;
    if (data->path_len == 0) {
        return;
    }
    uint16_t custom_index = 0;
    const struct custom_gesture_def *custom =
        match_custom_gesture(
            cfg,
            data->path,
            data->path_len,
            &custom_index
        );
    if (custom) {
        LOG_INF("Custom gesture matched: %u", custom_index);
        reset_path(data);
        emit_custom(data, custom, custom_index, keep_pressed);
        return;
    }
    const struct gesture_def *gesture =
        match_default_gesture(
            cfg,
            data->path,
            data->path_len
        );
    if (gesture && gesture->key_id < THUMBY_GESTURE_COUNT) {
        LOG_INF("Default gesture matched: %u", gesture->key_id);
        uint8_t key_id = gesture->key_id;
        reset_path(data);
        emit_default(data, key_id, keep_pressed);
        return;
    }
    LOG_DBG("Gesture not found");
    reset_path(data);
}

static void hold_handler(struct k_work *work) {
    struct k_work_delayable *dwork =
        k_work_delayable_from_work(work);
    struct kscan_thumby_data *data =
        CONTAINER_OF(dwork, struct kscan_thumby_data, hold_work);
    if (!data->enabled || data->stable_mask == 0 ||
        data->path_len == 0) {
        return;
    }
    resolve_gesture(data, true);
}

static void transition_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct kscan_thumby_data *data = CONTAINER_OF(dwork, struct kscan_thumby_data, transition_work);
    if (data->mode == SCANNER_DIRECT) {
        if (!data->enabled || !data->direct_pending || data->raw_mask != data->pending_mask) {
            return;
        }
        uint8_t previous = data->stable_mask;
        uint8_t current = data->pending_mask;
        data->stable_mask = current;
        data->pending_mask = 0;
        data->direct_pending = false;
        for (int i = 0; i < NUM_PHYSICAL_KEYS; i++) {
            bool was_pressed = (previous & BIT(i)) != 0;
            bool is_pressed = (current & BIT(i)) != 0;
            if (was_pressed != is_pressed && data->callback) {
                data->callback(data->dev, 0, i, is_pressed);
            }
        }
        return;
    }
    const struct kscan_thumby_config *cfg = data->dev->config;
    if (!data->enabled || data->pending_mask == 0 || data->raw_mask != data->pending_mask) {
        return;
    }
    data->stable_mask = data->pending_mask;
    data->pending_mask = 0;
    if (data->output_active) {
        release_output(data);
    }
    int position = position_from_mask(data->stable_mask);
    if (position >= 0) {
        append_position(data, position);
    }
    if (data->path_len > 0) {
        k_work_reschedule(&data->hold_work, K_MSEC(cfg->gesture_hold_timeout_ms));
    }
}

static void finish_gesture(struct kscan_thumby_data *data) {
    k_work_cancel_delayable(&data->transition_work);
    k_work_cancel_delayable(&data->hold_work);
    data->pending_mask = 0;
    data->stable_mask = 0;
    if (data->path_len > 0) {
        resolve_gesture(data, false);
    }
    release_output(data);
}

static void scan_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct kscan_thumby_data *data = CONTAINER_OF(
      dwork, struct kscan_thumby_data, scan_work
    );
    const struct kscan_thumby_config *cfg = data->dev->config;
    if (!data->enabled || !data->callback) {
        return;
    }
    enum scanner_mode new_mode = is_direct_layer(cfg, zmk_keymap_highest_layer_active()) ? SCANNER_DIRECT : SCANNER_GESTURE;
    if (new_mode != data->mode) {
        k_work_cancel_delayable(&data->transition_work);
        k_work_cancel_delayable(&data->hold_work);
        if (data->mode == SCANNER_DIRECT) {
            release_direct_keys(data);
            if (new_mode == SCANNER_GESTURE) {
                data->ignore_until_release = true;
            }
        } else {
            release_output(data);
            reset_path(data);
        }
        data->raw_mask = 0;
        data->stable_mask = 0;
        data->pending_mask = 0;
        data->direct_pending = false;
        data->mode = new_mode;
    }
    bool read_error = false;
    uint8_t mask = 0;
    for (int i = 0; i < NUM_PHYSICAL_KEYS; i++) {
        int value = gpio_pin_get_dt(&cfg->inputs[i]);
        if (value < 0) {
            LOG_ERR("Failed reading switch %d: %d", i, value);
            read_error = true;
            break;
        }
        if (value) {
            mask |= BIT(i);
        }
    }
    if (read_error) {
        if (data->enabled) {
            k_work_reschedule(&data->scan_work, K_MSEC(cfg->scan_interval_ms));
        }
        return;
    }
    data->raw_mask = mask;
    if (data->ignore_until_release) {
        if (mask == 0) {
            data->ignore_until_release = false;
        }
        if (data->enabled) {
            k_work_reschedule(
                &data->scan_work,
                K_MSEC(cfg->scan_interval_ms)
            );
        }
        return;
    }
    if (data->mode == SCANNER_DIRECT) {
        if (mask == data->stable_mask) {
            k_work_cancel_delayable(&data->transition_work);
            data->pending_mask = 0;
            data->direct_pending = false;
        } else if (!data->direct_pending || mask != data->pending_mask) {
            data->pending_mask = mask;
            data->direct_pending = true;
            k_work_reschedule(&data->transition_work, K_MSEC(cfg->transition_debounce_ms));
        }
        if (data->enabled) {
            k_work_reschedule(&data->scan_work, K_MSEC(cfg->scan_interval_ms));
        }
        return;
    }
    if (mask == 0) {
        if (data->stable_mask != 0 || data->path_len > 0 || data->output_active || data->pending_mask != 0) {
            finish_gesture(data);
        } else {
            k_work_cancel_delayable(&data->transition_work);
            k_work_cancel_delayable(&data->hold_work);
            data->pending_mask = 0;
        }
    } else if (mask == data->stable_mask) {
        bool transition_was_pending = data->pending_mask != 0;
        k_work_cancel_delayable(&data->transition_work);
        data->pending_mask = 0;
        if (transition_was_pending && data->path_len > 0) {
            k_work_reschedule(&data->hold_work, K_MSEC(cfg->gesture_hold_timeout_ms));
        }
    } else {
        k_work_cancel_delayable(&data->hold_work);
        if (mask != data->pending_mask) {
            data->pending_mask = mask;
            k_work_reschedule(&data->transition_work, K_MSEC(cfg->transition_debounce_ms));
        }
    }
    if (data->enabled) {
        k_work_reschedule(&data->scan_work, K_MSEC(cfg->scan_interval_ms));
    }
}

static int kscan_thumby_configure(
    const struct device *dev,
    kscan_callback_t callback
) {
    struct kscan_thumby_data *data = dev->data;
    data->callback = callback;
    return 0;
}

static int kscan_thumby_enable(const struct device *dev) {
    struct kscan_thumby_data *data = dev->data;
    const struct kscan_thumby_config *cfg = dev->config;
    for (int i = 0; i < NUM_PHYSICAL_KEYS; i++) {
        if (!gpio_is_ready_dt(&cfg->inputs[i])) {
            LOG_ERR("GPIO controller for switch %d is not ready", i);
            return -ENODEV;
        }
        int ret = gpio_pin_configure_dt(
            &cfg->inputs[i],
            GPIO_INPUT
        );
        if (ret < 0) {
            LOG_ERR("Failed configuring switch %d: %d", i, ret);
            return ret;
        }
    }
    data->raw_mask = 0;
    data->stable_mask = 0;
    data->pending_mask = 0;
    data->path_len = 0;
    data->output_active = false;
    data->output_type = OUTPUT_NONE;
    data->enabled = true;
    data->mode = SCANNER_GESTURE;
    data->direct_pending = false;
    k_work_schedule(&data->scan_work, K_NO_WAIT);
    LOG_INF("Thumby scanner enabled");
    return 0;
}

static int kscan_thumby_disable(const struct device *dev) {
    struct kscan_thumby_data *data = dev->data;
    data->enabled = false;
    k_work_cancel_delayable(&data->scan_work);
    k_work_cancel_delayable(&data->transition_work);
    k_work_cancel_delayable(&data->hold_work);
    if (data->mode == SCANNER_DIRECT) {
        release_direct_keys(data);
    } else {
        release_output(data);
    }
    reset_path(data);
    data->raw_mask = 0;
    data->stable_mask = 0;
    data->pending_mask = 0;
    data->direct_pending = false;
    return 0;
}

static const struct kscan_driver_api kscan_thumby_api = {
    .config = kscan_thumby_configure,
    .enable_callback = kscan_thumby_enable,
    .disable_callback = kscan_thumby_disable,
};

static int kscan_thumby_init(const struct device *dev) {
    struct kscan_thumby_data *data = dev->data;
    data->dev = dev;
    data->raw_mask = 0;
    data->stable_mask = 0;
    data->pending_mask = 0;
    data->path_len = 0;
    data->callback = NULL;
    data->enabled = false;
    data->output_active = false;
    data->output_type = OUTPUT_NONE;
    data->mode = SCANNER_GESTURE;
    data->direct_pending = false;
    k_work_init_delayable(&data->scan_work, scan_handler);
    k_work_init_delayable(&data->transition_work, transition_handler);
    k_work_init_delayable(&data->hold_work, hold_handler);
    return 0;
}

#define KSCAN_THUMBY_INST(n) \
    static const struct gesture_def gestures_##n[] = { \
        DT_FOREACH_CHILD(DT_DRV_INST(n), DEFAULT_GESTURE_ENTRY) \
    }; \
    static const struct custom_gesture_def custom_gestures_##n[] = { \
        DT_FOREACH_CHILD(DT_NODELABEL(gestures), CUSTOM_GESTURE_ENTRY) \
    }; \
    static const uint8_t direct_layers_##n[] = { \
        DT_FOREACH_PROP_ELEM(DT_DRV_INST(n), direct_layers, DIRECT_LAYER_ENTRY) \
    }; \
    static struct kscan_thumby_data data_##n; \
    static const struct kscan_thumby_config config_##n = { \
        .inputs = { \
            GPIO_DT_SPEC_INST_GET_BY_IDX(n, input_gpios, 0), \
            GPIO_DT_SPEC_INST_GET_BY_IDX(n, input_gpios, 1), \
            GPIO_DT_SPEC_INST_GET_BY_IDX(n, input_gpios, 2), \
            GPIO_DT_SPEC_INST_GET_BY_IDX(n, input_gpios, 3), \
        }, \
        .transition_debounce_ms = DT_INST_PROP(n, transition_debounce_ms), \
        .gesture_hold_timeout_ms = DT_INST_PROP(n, gesture_hold_timeout_ms), \
        .scan_interval_ms = DT_INST_PROP(n, scan_interval_ms), \
        .gestures = gestures_##n, \
        .gesture_count = ARRAY_SIZE(gestures_##n), \
        .custom_gestures = custom_gestures_##n, \
        .custom_gesture_count = ARRAY_SIZE(custom_gestures_##n), \
        .direct_layers = direct_layers_##n, \
        .direct_layer_count = ARRAY_SIZE(direct_layers_##n), \
    }; \
    DEVICE_DT_INST_DEFINE( \
        n, \
        kscan_thumby_init, \
        NULL, \
        &data_##n, \
        &config_##n, \
        POST_KERNEL, \
        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, \
        &kscan_thumby_api \
    );

DT_INST_FOREACH_STATUS_OKAY(KSCAN_THUMBY_INST)
