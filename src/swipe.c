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

#include <dt-bindings/behaviors/thumby.h>

LOG_MODULE_REGISTER(thumby_swipe, CONFIG_ZMK_LOG_LEVEL);

#define NUM_PHYSICAL_KEYS 4
#define NUM_LOGICAL_KEYS 9
#define MAX_PATH_LENGTH 16
#define OUTPUT_TAP_MS 10

/* Physical masks */
#define TOP_LEFT_SWITCH_MASK BIT(TOP_LEFT_SWITCH)
#define TOP_RIGHT_SWITCH_MASK BIT(TOP_RIGHT_SWITCH)
#define BOTTOM_LEFT_SWITCH_MASK BIT(BOTTOM_LEFT_SWITCH)
#define BOTTOM_RIGHT_SWITCH_MASK BIT(BOTTOM_RIGHT_SWITCH)

/* Virtual position masks */
static const uint8_t logical_masks[NUM_LOGICAL_KEYS] = {
    [TOP_LEFT_KEY] = TOP_LEFT_SWITCH_MASK,
    [TOP_KEY] = TOP_LEFT_SWITCH_MASK | TOP_RIGHT_SWITCH_MASK,
    [TOP_RIGHT_KEY] = TOP_RIGHT_SWITCH_MASK,

    [LEFT_KEY] = TOP_LEFT_SWITCH_MASK | BOTTOM_LEFT_SWITCH_MASK,
    [CENTER_KEY] = TOP_LEFT_SWITCH_MASK | TOP_RIGHT_SWITCH_MASK |
               BOTTOM_LEFT_SWITCH_MASK | BOTTOM_RIGHT_SWITCH_MASK,
    [RIGHT_KEY] = TOP_RIGHT_SWITCH_MASK | BOTTOM_RIGHT_SWITCH_MASK,

    [BOTTOM_LEFT_KEY] = BOTTOM_LEFT_SWITCH_MASK,
    [BOTTOM_KEY] = BOTTOM_LEFT_SWITCH_MASK | BOTTOM_RIGHT_SWITCH_MASK,
    [BOTTOM_RIGHT_KEY] = BOTTOM_RIGHT_SWITCH_MASK,
};

/* Gesture definitions */
struct gesture_def {
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    uint8_t key_id;
};

struct swipe_config {
    uint32_t debounce_ms;
    const struct gesture_def *gestures;
    uint16_t gesture_count;
};

/* Runtime state */
struct swipe_data {
    const struct device *dev;
    uint8_t pressed_mask;
    uint8_t path[MAX_PATH_LENGTH];
    uint8_t path_len;
    bool output_active;
    struct zmk_behavior_binding output;
    struct zmk_behavior_binding_event output_event;
    struct k_work_delayable transition_work;
    struct k_work_delayable tap_release_work;
};

/* Virtual keymap
 *
 * Each child of thumby_virtual_keymap represents one ZMK layer.
 * Every layer must contain THUMBY_GESTURE_COUNT bindings.
 */
#define VIRTUAL_LAYER_ENTRY(node) \
    { LISTIFY(THUMBY_GESTURE_COUNT, ZMK_KEYMAP_EXTRACT_BINDING, (,), node) },

static const struct zmk_behavior_binding
    virtual_keymap[ZMK_KEYMAP_LAYERS_LEN][THUMBY_GESTURE_COUNT] = {
        DT_FOREACH_CHILD(DT_NODELABEL(thumby_virtual_keymap),
                         VIRTUAL_LAYER_ENTRY)
    };

/* Output lifecycle */
static void release_output(struct swipe_data *data) {
    if (!data->output_active) {
        return;
    }
    k_work_cancel_delayable(&data->tap_release_work);
    zmk_behavior_invoke_binding(
        &data->output,
        data->output_event,
        false
    );
    data->output_active = false;
}

static void press_output(
    struct swipe_data *data,
    const struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event
) {
    release_output(data);
    data->output = *binding;
    data->output_event = event;
    int ret = zmk_behavior_invoke_binding(
        &data->output,
        data->output_event,
        true
    );
    if (ret < 0) {
        LOG_ERR("Failed to invoke gesture behavior: %d", ret);
        return;
    }
    data->output_active = true;
    k_work_schedule(
        &data->tap_release_work,
        K_MSEC(OUTPUT_TAP_MS)
    );
}

static void tap_release_handler(struct k_work *work) {
    struct k_work_delayable *dwork =
        k_work_delayable_from_work(work);
    struct swipe_data *data =
        CONTAINER_OF(dwork, struct swipe_data, tap_release_work);
    release_output(data);
}

/* Position lookup */
static int logical_index(uint8_t mask) {
    for (int i = 0; i < NUM_LOGICAL_KEYS; i++) {
        if (logical_masks[i] == mask) {
            return i;
        }
    }
    return -1;
}

/* Path handling */
static void reset_path(struct swipe_data *data) {
    data->path_len = 0;
}

static void append_position(
    struct swipe_data *data,
    uint8_t mask
) {
    int index = logical_index(mask);
    if (index < 0) {
        LOG_WRN("Invalid logical mask: %u", mask);
        return;
    }
    if (data->path_len > 0 &&
        data->path[data->path_len - 1] == index) {
        return;
    }
    if (data->path_len >= MAX_PATH_LENGTH) {
        LOG_WRN("Gesture path overflow");
        return;
    }
    data->path[data->path_len++] = index;
    LOG_DBG(
        "Path append: position=%d length=%u",
        index,
        data->path_len
    );
}

/* Gesture matching */
static const struct gesture_def *match_path(
    const struct swipe_config *cfg,
    const uint8_t *path,
    uint8_t path_len
) {
    for (int i = 0; i < cfg->gesture_count; i++) {
        const struct gesture_def *gesture = &cfg->gestures[i];
        if (gesture->path_len != path_len) {
            continue;
        }
        if (memcmp(gesture->path, path, path_len) == 0) {
            return gesture;
        }
    }
    return NULL;
}

/* Dispatch recognized gesture */
static void resolve_gesture(struct swipe_data *data) {
    const struct swipe_config *cfg = data->dev->config;
    if (data->path_len == 0) {
        return;
    }
    LOG_INF("Resolving gesture, length=%u", data->path_len);
    const struct gesture_def *gesture = match_path(
        cfg,
        data->path,
        data->path_len
    );
    if (!gesture) {
        LOG_INF("Gesture not found");
        reset_path(data);
        return;
    }
    if (gesture->key_id >= THUMBY_GESTURE_COUNT) {
        LOG_ERR("Invalid gesture ID: %u", gesture->key_id);
        reset_path(data);
        return;
    }
    uint8_t layer = zmk_keymap_highest_layer_active();
    if (layer >= ZMK_KEYMAP_LAYERS_LEN) {
        LOG_ERR("Invalid active layer: %u", layer);
        reset_path(data);
        return;
    }
    const struct zmk_behavior_binding *binding =
        &virtual_keymap[layer][gesture->key_id];
    struct zmk_behavior_binding_event event = {
        .layer = layer,
        .position = gesture->key_id,
        .timestamp = k_uptime_get(),
    };
    LOG_INF(
        "Gesture ID=%u layer=%u",
        gesture->key_id,
        layer
    );
    if (binding->behavior_dev != NULL) {
        press_output(data, binding, event);
    }
    reset_path(data);
}

/* Transition handling */
static void transition_handler(struct k_work *work) {
    struct k_work_delayable *dwork =
        k_work_delayable_from_work(work);
    struct swipe_data *data =
        CONTAINER_OF(dwork, struct swipe_data, transition_work);
    LOG_DBG(
        "Transition: mask=%u path_len=%u",
        data->pressed_mask,
        data->path_len
    );
    if (data->pressed_mask != 0) {
        append_position(data, data->pressed_mask);
        return;
    }
    resolve_gesture(data);
}

/* Physical input */
static int swipe_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event
) {
    const struct device *dev =
        zmk_behavior_get_binding(binding->behavior_dev);
    if (!dev) {
        return -ENODEV;
    }
    struct swipe_data *data = dev->data;
    const struct swipe_config *cfg = dev->config;
    if (event.position >= NUM_PHYSICAL_KEYS) {
        return -EINVAL;
    }
    data->pressed_mask |= BIT(event.position);
    LOG_DBG(
        "Pressed: position=%u mask=%u",
        event.position,
        data->pressed_mask
    );
    k_work_reschedule(
        &data->transition_work,
        K_MSEC(cfg->debounce_ms)
    );
    return ZMK_BEHAVIOR_OPAQUE;
}

static int swipe_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event
) {
    const struct device *dev =
        zmk_behavior_get_binding(binding->behavior_dev);
    if (!dev) {
        return -ENODEV;
    }
    struct swipe_data *data = dev->data;
    const struct swipe_config *cfg = dev->config;
    if (event.position >= NUM_PHYSICAL_KEYS) {
        return -EINVAL;
    }
    data->pressed_mask &= ~BIT(event.position);
    LOG_DBG(
        "Released: position=%u mask=%u",
        event.position,
        data->pressed_mask
    );
    k_work_reschedule(
        &data->transition_work,
        K_MSEC(cfg->debounce_ms)
    );
    return ZMK_BEHAVIOR_OPAQUE;
}

/* Behavior API */
static const struct behavior_driver_api swipe_api = {
    .binding_pressed = swipe_pressed,
    .binding_released = swipe_released,
};

/* Initialization */
static int swipe_init(const struct device *dev) {
    struct swipe_data *data = dev->data;
    LOG_INF("Thumby Swipe initialized");
    data->dev = dev;
    data->pressed_mask = 0;
    data->path_len = 0;
    data->output_active = false;
    k_work_init_delayable(
        &data->transition_work,
        transition_handler
    );
    k_work_init_delayable(
        &data->tap_release_work,
        tap_release_handler
    );
    return 0;
}

/* Devicetree parsing */
#define SWIPE_PATH_ENTRY(node, prop, idx) \
    DT_PROP_BY_IDX(node, prop, idx),

#define SWIPE_ENTRY(node) { \
    .path_len = DT_PROP_LEN(node, path), \
    .path = { \
        DT_FOREACH_PROP_ELEM(node, path, SWIPE_PATH_ENTRY) \
    }, \
    .key_id = DT_PROP(node, key_id), \
},

#define SWIPE_INST(n) \
    static const struct gesture_def gestures_##n[] = { \
        DT_FOREACH_CHILD(DT_DRV_INST(n), SWIPE_ENTRY) \
    }; \
    static struct swipe_data data_##n; \
    static const struct swipe_config config_##n = { \
        .debounce_ms = DT_INST_PROP(n, transition_debounce_ms), \
        .gestures = gestures_##n, \
        .gesture_count = ARRAY_SIZE(gestures_##n), \
    }; \
    BEHAVIOR_DT_INST_DEFINE( \
        n, \
        swipe_init, \
        NULL, \
        &data_##n, \
        &config_##n, \
        POST_KERNEL, \
        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, \
        &swipe_api \
    );

DT_INST_FOREACH_STATUS_OKAY(SWIPE_INST)
