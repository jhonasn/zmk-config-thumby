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

#define MAX_PATH 4
#define NUM_LOGICAL 9
#define NUM_KEYS 4

static const uint8_t logical_masks[NUM_LOGICAL] = {
    1, 3, 2, 5, 15, 10, 4, 12, 8
};

struct swipe_def {
    uint8_t len;
    uint8_t path[MAX_PATH];

    struct zmk_behavior_binding base;
    struct zmk_behavior_binding shifted;
    struct zmk_behavior_binding numeric;
};

struct swipe_config {
    uint32_t interval_ms;
    uint32_t debounce_ms;
    uint16_t count;
    const struct swipe_def *swipes;
};

struct swipe_data {
    const struct device *dev;

    uint8_t pressed_mask;
    uint8_t path[MAX_PATH];
    uint8_t path_len;

    bool output_active;
    bool output_hold;

    bool shift_oneshot;
    bool shift_locked;

    struct zmk_behavior_binding output;
    struct zmk_behavior_binding_event output_event;

    struct k_timer gesture_timer;
    struct k_work_delayable transition_work;
    struct k_work_delayable tap_release_work;
};

/* ---------------------------------------------------------
 * Output handling
 * --------------------------------------------------------- */

static void release_output(struct swipe_data *data)
{
    if (!data->output_active) {
        return;
    }

    LOG_INF("OUTPUT RELEASE");

    k_work_cancel_delayable(&data->tap_release_work);

    zmk_behavior_invoke_binding(
        &data->output,
        data->output_event,
        false
    );

    data->output_active = false;
    data->output_hold = false;
}

static void press_output(
    struct swipe_data *data,
    const struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event,
    bool hold
)
{
    LOG_INF("OUTPUT PRESS: behavior=%s hold=%d",
            binding->behavior_dev, hold);

    release_output(data);

    data->output = *binding;
    data->output_event = event;

    zmk_behavior_invoke_binding(
        &data->output,
        data->output_event,
        true
    );

    data->output_active = true;
    data->output_hold = hold;

    if (!hold) {
        k_work_schedule(
            &data->tap_release_work,
            K_MSEC(10)
        );
    }
}

static void tap_release_handler(struct k_work *work)
{
    struct k_work_delayable *dwork =
        k_work_delayable_from_work(work);

    struct swipe_data *data =
        CONTAINER_OF(
            dwork,
            struct swipe_data,
            tap_release_work
        );

    LOG_INF("TAP RELEASE TIMER");

    release_output(data);
}

/* ---------------------------------------------------------
 * Gesture matching
 * --------------------------------------------------------- */

static int logical_index(uint8_t mask)
{
    for (int i = 0; i < NUM_LOGICAL; i++) {
        if (logical_masks[i] == mask) {
            return i;
        }
    }

    return -1;
}

static void append_position(
    struct swipe_data *data,
    uint8_t mask
)
{
    if (mask == 0) {
        return;
    }

    if (logical_index(mask) < 0) {
        LOG_WRN("INVALID MASK: %d", mask);
        return;
    }

    if (data->path_len > 0 &&
        data->path[data->path_len - 1] == mask) {
        return;
    }

    if (data->path_len >= MAX_PATH) {
        LOG_WRN("GESTURE PATH OVERFLOW");
        data->path_len = 0;
    }

    data->path[data->path_len++] = mask;

    LOG_INF("APPEND POSITION: mask=%d path_len=%d",
            mask, data->path_len);
}

static const struct swipe_def *match_path(
    const struct swipe_config *cfg,
    const uint8_t *path,
    uint8_t len
)
{
    for (int i = 0; i < cfg->count; i++) {
        const struct swipe_def *swipe =
            &cfg->swipes[i];

        if (swipe->len != len) {
            continue;
        }

        if (memcmp(swipe->path, path, len) == 0) {
            return swipe;
        }
    }

    return NULL;
}

/* ---------------------------------------------------------
 * Layer gestures
 * --------------------------------------------------------- */

static bool process_system_gesture(
    struct swipe_data *data
)
{
    const uint8_t *p = data->path;
    const uint8_t len = data->path_len;

    /* E -> O */
    if (len == 2 && p[0] == 10 && p[1] == 2) {

        LOG_INF("SYSTEM GESTURE: SHIFT");

        if (!data->shift_locked) {
            zmk_keymap_layer_activate(2);

            if (data->shift_oneshot) {
                data->shift_locked = true;
                data->shift_oneshot = false;
            } else {
                data->shift_oneshot = true;
            }
        }

        return true;
    }

    /* E -> A */
    if (len == 2 && p[0] == 10 && p[1] == 8) {

        LOG_INF("SYSTEM GESTURE: BASE");

        zmk_keymap_layer_deactivate(1);
        zmk_keymap_layer_deactivate(2);

        data->shift_oneshot = false;
        data->shift_locked = false;

        return true;
    }

    /* M -> I -> M */
    if (len == 3 &&
        p[0] == 3 &&
        p[1] == 12 &&
        p[2] == 3) {

        LOG_INF("SYSTEM GESTURE: NUMBER");

        zmk_keymap_layer_activate(1);
        zmk_keymap_layer_deactivate(2);

        data->shift_oneshot = false;
        data->shift_locked = false;

        return true;
    }

    /* I -> M -> I */
    if (len == 3 &&
        p[0] == 12 &&
        p[1] == 3 &&
        p[2] == 12) {

        LOG_INF("SYSTEM GESTURE: BASE");

        zmk_keymap_layer_deactivate(1);
        zmk_keymap_layer_deactivate(2);

        data->shift_oneshot = false;
        data->shift_locked = false;

        return true;
    }

    return false;
}

/* ---------------------------------------------------------
 * Resolve gesture
 * --------------------------------------------------------- */

static void resolve_gesture(struct swipe_data *data)
{
    const struct swipe_config *cfg = data->dev->config;

    LOG_INF("RESOLVE: path_len=%d mask=%d",
            data->path_len, data->pressed_mask);

    if (data->path_len == 0) {
        LOG_INF("RESOLVE: EMPTY PATH");
        return;
    }

    if (process_system_gesture(data)) {
        data->path_len = 0;
        return;
    }

    const struct swipe_def *swipe =
        match_path(cfg, data->path, data->path_len);

    if (!swipe) {
        LOG_WRN("GESTURE NOT MATCHED");

        data->path_len = 0;
        return;
    }

    LOG_INF("GESTURE MATCHED");

    const struct zmk_behavior_binding *output =
        &swipe->base;

    if (zmk_keymap_layer_active(1)) {
        output = &swipe->numeric;
        LOG_INF("OUTPUT LAYER: NUMBER");
    } else if (zmk_keymap_layer_active(2)) {
        output = &swipe->shifted;
        LOG_INF("OUTPUT LAYER: SHIFT");
    } else {
        LOG_INF("OUTPUT LAYER: BASE");
    }

    struct zmk_behavior_binding_event event = {
        .layer = zmk_keymap_highest_layer_active(),
        .position = 0,
        .timestamp = k_uptime_get(),
    };

    /*
     * Simple mode:
     * Hold the output while the final physical chord
     * remains pressed. Release it on physical release.
     */
    bool hold = data->pressed_mask != 0;

    press_output(data, output, event, hold);

    if (data->shift_oneshot && !data->shift_locked) {
        zmk_keymap_layer_deactivate(2);
        data->shift_oneshot = false;
    }

    data->path_len = 0;
}

static void gesture_timer_handler(struct k_timer *timer)
{
    struct swipe_data *data =
        CONTAINER_OF(
            timer,
            struct swipe_data,
            gesture_timer
        );

    LOG_INF("GESTURE TIMER FIRED");

    resolve_gesture(data);
}

/* ---------------------------------------------------------
 * Stable transition processing
 * --------------------------------------------------------- */

static void transition_handler(struct k_work *work)
{
    struct k_work_delayable *dwork =
        k_work_delayable_from_work(work);

    struct swipe_data *data =
        CONTAINER_OF(
            dwork,
            struct swipe_data,
            transition_work
        );

    LOG_INF("TRANSITION: mask=%d path_len=%d",
            data->pressed_mask, data->path_len);

    if (data->pressed_mask != 0 &&
        data->output_active &&
        data->output_hold) {

        release_output(data);
    }

    if (data->pressed_mask != 0) {
        append_position(
            data,
            data->pressed_mask
        );
    }

    if (data->path_len > 0) {
        const struct swipe_config *cfg =
            data->dev->config;

        LOG_INF("START GESTURE TIMER: %d ms",
                cfg->interval_ms);

        k_timer_start(
            &data->gesture_timer,
            K_MSEC(cfg->interval_ms),
            K_NO_WAIT
        );
    }

    if (data->pressed_mask == 0 &&
        data->output_active &&
        data->output_hold) {

        release_output(data);
    }
}

/* ---------------------------------------------------------
 * Physical key events
 * --------------------------------------------------------- */

static int swipe_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event
)
{
    const struct device *dev =
        zmk_behavior_get_binding(binding->behavior_dev);

    if (!dev) {
        LOG_ERR("DEVICE NOT FOUND");
        return -ENODEV;
    }

    struct swipe_data *data = dev->data;

    if (event.position >= NUM_KEYS) {
        LOG_ERR("INVALID POSITION: %d", event.position);
        return -EINVAL;
    }

    LOG_INF("PRESSED: position=%d mask_before=%d",
            event.position, data->pressed_mask);

    if (data->pressed_mask == 0) {
        if (data->output_active) {
            release_output(data);
        }

        data->path_len = 0;
        k_timer_stop(&data->gesture_timer);
    }

    data->pressed_mask |= BIT(event.position);

    LOG_INF("PRESSED: mask_after=%d", data->pressed_mask);

    const struct swipe_config *cfg = dev->config;

    k_work_reschedule(
        &data->transition_work,
        K_MSEC(cfg->debounce_ms)
    );

    return ZMK_BEHAVIOR_OPAQUE;
}

static int swipe_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event
)
{
    const struct device *dev =
        zmk_behavior_get_binding(binding->behavior_dev);

    if (!dev) {
        LOG_ERR("DEVICE NOT FOUND ON RELEASE");
        return -ENODEV;
    }

    struct swipe_data *data = dev->data;

    if (event.position >= NUM_KEYS) {
        LOG_ERR("INVALID RELEASE POSITION: %d",
                event.position);
        return -EINVAL;
    }

    LOG_INF("RELEASED: position=%d mask_before=%d",
            event.position, data->pressed_mask);

    data->pressed_mask &= ~BIT(event.position);

    LOG_INF("RELEASED: mask_after=%d", data->pressed_mask);

    const struct swipe_config *cfg = dev->config;

    k_work_reschedule(
        &data->transition_work,
        K_MSEC(cfg->debounce_ms)
    );

    return ZMK_BEHAVIOR_OPAQUE;
}

/* ---------------------------------------------------------
 * Behavior API
 * --------------------------------------------------------- */

static const struct behavior_driver_api swipe_api = {
    .binding_pressed = swipe_pressed,
    .binding_released = swipe_released,
};

static int swipe_init(const struct device *dev)
{
    struct swipe_data *data = dev->data;

    LOG_INF("SWIPE INIT");

    data->dev = dev;
    data->pressed_mask = 0;
    data->path_len = 0;

    data->output_active = false;
    data->output_hold = false;

    data->shift_oneshot = false;
    data->shift_locked = false;

    k_timer_init(
        &data->gesture_timer,
        gesture_timer_handler,
        NULL
    );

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

/* ---------------------------------------------------------
 * Devicetree binding generation
 * --------------------------------------------------------- */

#define SWIPE_BINDING(node, prop) { \
    .behavior_dev = DEVICE_DT_NAME( \
        DT_PHANDLE_BY_IDX(node, prop, 0)), \
    .param1 = DT_PHA_BY_IDX(node, prop, 0, param1), \
    .param2 = 0, \
}

#define SWIPE_ENTRY(node) { \
    .len = DT_PROP(node, path_len), \
    .path = { \
        DT_PROP_BY_IDX(node, path, 0), \
        DT_PROP_BY_IDX(node, path, 1), \
        DT_PROP_BY_IDX(node, path, 2), \
        DT_PROP_BY_IDX(node, path, 3), \
    }, \
    .base = SWIPE_BINDING(node, base), \
    .shifted = SWIPE_BINDING(node, shifted), \
    .numeric = SWIPE_BINDING(node, numeric), \
},

#define SWIPE_INST(n) \
    static const struct swipe_def swipes_##n[] = { \
        DT_FOREACH_CHILD(DT_DRV_INST(n), SWIPE_ENTRY) \
    }; \
    static struct swipe_data data_##n; \
    static const struct swipe_config config_##n = { \
        .interval_ms = DT_INST_PROP(n, swipe_interval_ms), \
        .debounce_ms = DT_INST_PROP(n, transition_debounce_ms), \
        .count = ARRAY_SIZE(swipes_##n), \
        .swipes = swipes_##n, \
    }; \
    BEHAVIOR_DT_INST_DEFINE( \
        n, swipe_init, NULL, \
        &data_##n, &config_##n, \
        POST_KERNEL, \
        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, \
        &swipe_api \
    );

DT_INST_FOREACH_STATUS_OKAY(SWIPE_INST)
