// Навигация и индикация тревоги: нижняя строка M5Stack/CoreS3 и индикатор T-Display.
#include "app_constants.h"
#include "ui_navigation.h"
#include "ui_layout.h"
#include "fonts.h"
#include <cstdio>
#include <cstring>

namespace {
struct AlarmWidgets {
    lv_obj_t* screen = nullptr;
    lv_obj_t* bar = nullptr;
    lv_obj_t* button = nullptr;
    lv_obj_t* label = nullptr;
    lv_obj_t* timer = nullptr;
    lv_obj_t* slash = nullptr;
};
AlarmWidgets alarm_views[2]; // Main screen and clock; both remain alive during transitions.
struct IndicatorState {
    bool enabled = false, valid = false, sounding = false, available = true, critical = false;
    uint32_t remaining = 0;
} indicator_state;

AlarmWidgets* register_screen(lv_obj_t* screen) {
    if (!screen) return nullptr;
    for (auto& view : alarm_views) if (view.screen == screen) return nullptr;
    for (auto& view : alarm_views) if (!view.screen) { view.screen = screen; return &view; }
    return nullptr;
}
void remember_status(bool enabled, bool valid, bool sounding, bool available, uint32_t remaining, bool critical) {
    indicator_state.enabled = enabled; indicator_state.valid = valid;
    indicator_state.sounding = sounding; indicator_state.available = available;
    indicator_state.remaining = remaining; indicator_state.critical = critical;
}
}

#if defined(BOARD_USES_M5UNIFIED)
namespace ui_navigation {
namespace {
constexpr int32_t swipe_threshold = app_constants::swipe_threshold_px;
constexpr uint32_t alarm_background = 0x101010;

Callback on_action = nullptr;
bool snooze_pending = false;
bool alarm_sounding = false;
bool alarm_touch_pending = false;
bool touch_consumed = false;
int current_mode = -1;
bool portal_was_active = false;
bool pointer_down = false;
bool tracking = false;
int16_t start_x = 0, start_y = 0;
int16_t last_x = 0, last_y = 0;
bool action_pending = false;
Action pending_action = Action::SwitchLeft;

void queue(Action action) {
    pending_action = action;
    action_pending = true;
}

void align_alarm_status(const AlarmWidgets& view, bool paused) {
    auto* alarm_button = view.button;
    auto* alarm_label = view.label;
    auto* alarm_timer = view.timer;
    // Размер цифр как у дельты; значок и таймер центрируются вместе.
    lv_obj_update_layout(alarm_button);
    const int timer_width = paused ? lv_obj_get_width(alarm_timer) : 0;
    lv_obj_align(alarm_label, LV_ALIGN_CENTER, paused ? -(timer_width + 12) / 2 : 0, 0);
    lv_obj_align(alarm_timer, LV_ALIGN_CENTER, 30, 3);
}
}

void attach(lv_obj_t* screen) {
    auto* view = register_screen(screen);
    if (!view) return;
    auto& reserved_bar = view->bar;
    auto& alarm_button = view->button;
    auto& alarm_label = view->label;
    auto& alarm_timer = view->timer;
    auto& alarm_slash = view->slash;
    if (!reserved_bar) {
        reserved_bar = lv_obj_create(screen);
        lv_obj_remove_style_all(reserved_bar);
        lv_obj_remove_flag(reserved_bar, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(reserved_bar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(reserved_bar, lv_pct(100), ui_layout::reserved_bottom_height);
        // Content reserves 44 px of bottom padding; place the bar inside that space.
        lv_obj_align(reserved_bar, LV_ALIGN_BOTTOM_MID, 0, lv_obj_get_style_pad_bottom(screen, LV_PART_MAIN));
        lv_obj_set_style_bg_color(reserved_bar, lv_color_hex(alarm_background), 0);
        lv_obj_set_style_bg_opa(reserved_bar, LV_OPA_COVER, 0);

        alarm_button = lv_button_create(reserved_bar);
        lv_obj_remove_style_all(alarm_button);
        lv_obj_remove_flag(alarm_button, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(alarm_button, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(alarm_button, lv_color_hex(alarm_background), 0);
        lv_obj_set_style_bg_opa(alarm_button, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(alarm_button, lv_color_white(), 0);
        lv_obj_add_event_cb(alarm_button, [](lv_event_t*) {
            snooze_pending = true;
        }, LV_EVENT_CLICKED, nullptr);
        alarm_label = lv_label_create(alarm_button);
        lv_obj_set_style_text_font(alarm_label, &lv_font_montserrat_24, 0);
        lv_obj_set_style_text_align(alarm_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(alarm_label, 32);
        alarm_slash = lv_line_create(alarm_label);
        static const lv_point_precise_t slash_points[] = {{3, 25}, {29, 2}};
        lv_line_set_points(alarm_slash, slash_points, 2);
        lv_obj_set_style_line_width(alarm_slash, 2, 0);
        lv_obj_set_style_line_color(alarm_slash, lv_color_hex(0xFF0000), 0);
        lv_obj_remove_flag(alarm_slash, LV_OBJ_FLAG_CLICKABLE);
        alarm_timer = lv_label_create(alarm_button);
        lv_obj_set_style_text_font(alarm_timer, &volkswagen_medium_36, 0);
        lv_obj_t* labels[] = {alarm_label, alarm_timer};
        for (lv_obj_t* label : labels) {
            const int scale = label == alarm_label ? 384 : 256;
            lv_obj_set_style_transform_pivot_x(label, lv_pct(50), 0);
            lv_obj_set_style_transform_pivot_y(label, lv_pct(50), 0);
            lv_obj_set_style_transform_scale_x(label, scale, 0);
            lv_obj_set_style_transform_scale_y(label, scale, 0);
            lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE);
        }
        const auto state = indicator_state;
        set_alarm_status(state.enabled, state.valid, state.sounding, state.available, state.remaining, 0, false, state.critical);
    }
}

void init(Callback callback) {
    on_action = callback;
    tracking = false;
    action_pending = false;
    pointer_down = false;
    touch_consumed = false;
    alarm_touch_pending = false;
    snooze_pending = false;
    current_mode = -1;
    update(false, false);
}

void set_alarm_status(bool enabled, bool valid, bool sounding, bool audio_available,
                      uint32_t remaining_seconds, uint16_t, bool, bool critical) {
    alarm_sounding = enabled && sounding && remaining_seconds == 0;
    remember_status(enabled, valid, sounding, audio_available, remaining_seconds, critical);
    for (const auto& view : alarm_views) {
        auto* alarm_button = view.button;
        auto* alarm_label = view.label;
        auto* alarm_timer = view.timer;
        auto* alarm_slash = view.slash;
        if (!alarm_button) continue;
        if (enabled) lv_obj_remove_flag(alarm_button, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(alarm_button, LV_OBJ_FLAG_HIDDEN);
        const bool paused = enabled && audio_available && remaining_seconds;
        const char* symbol = LV_SYMBOL_MUTE;
        uint32_t color = 0x999999;
        if (enabled && !audio_available) {
            symbol = LV_SYMBOL_WARNING;
            color = 0xFF0000;
        } else if (paused) {
            color = 0xFF0000;
        } else if (enabled) {
            symbol = LV_SYMBOL_VOLUME_MAX;
            color = sounding ? (critical ? 0xFF0000 : 0xFFD166) : valid ? 0x00FF00 : 0x999999;
        }
        if (std::strcmp(lv_label_get_text(alarm_label), symbol) != 0)
            lv_label_set_text(alarm_label, symbol);
        lv_obj_set_style_text_color(alarm_label, lv_color_hex(color), 0);
        lv_obj_set_style_text_color(alarm_timer, lv_color_hex(color), 0);
        if (paused) lv_obj_remove_flag(alarm_slash, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(alarm_slash, LV_OBJ_FLAG_HIDDEN);
        char countdown[16] = {};
        // Неполная минута округляется вверх, чтобы до окончания паузы не показывать ноль.
        if (paused) std::snprintf(countdown, sizeof(countdown), "%lu",
            (unsigned long)(remaining_seconds / 60 + (remaining_seconds % 60 != 0)));
        if (std::strcmp(lv_label_get_text(alarm_timer), countdown) != 0)
            lv_label_set_text(alarm_timer, countdown);
        align_alarm_status(view, paused);
        if (enabled && audio_available) lv_obj_remove_state(alarm_button, LV_STATE_DISABLED);
        else lv_obj_add_state(alarm_button, LV_STATE_DISABLED);
    }
}

void update(bool logs_active, bool portal_active) {
    const int mode = logs_active ? 1 : (portal_active ? 2 : 0);
    if (mode == current_mode && portal_active == portal_was_active) return;
    current_mode = mode;
    portal_was_active = portal_active;
    tracking = false;
    action_pending = false;
    snooze_pending = false;

}

// Жест выбирается после отпускания; диагональные перемещения не запускают навигацию.
bool feed_touch(bool pressed, int16_t x, int16_t y) {
    if (pressed && !pointer_down && alarm_sounding && on_action) {
        touch_consumed = true;
        alarm_touch_pending = true;
        snooze_pending = false;
        action_pending = false;
        tracking = false;
    }
    if (touch_consumed) {
        pointer_down = pressed;
        if (!pressed) touch_consumed = false;
        return true;
    }
    if (pressed) {
        if (!pointer_down) {
            tracking = on_action && current_mode >= 0 && current_mode != 2
                    && !action_pending && x >= 0 && x < ui_layout::content_width()
                    && y >= 0 && y < ui_layout::content_height(current_mode == 0);
            start_x = x;
            start_y = y;
        }
        pointer_down = true;
        last_x = x;
        last_y = y;
        return false;
    }

    const bool complete = pointer_down && tracking;
    pointer_down = false;
    tracking = false;
    if (!complete || action_pending) return false;

    const int32_t dx = static_cast<int32_t>(last_x) - start_x;
    const int32_t dy = static_cast<int32_t>(last_y) - start_y;
    const int32_t ax = dx < 0 ? -dx : dx;
    const int32_t ay = dy < 0 ? -dy : dy;

    if (current_mode == 0 && ax >= swipe_threshold && ax * 2 >= ay * 3) {
        queue(dx < 0 ? Action::SwitchLeft : Action::SwitchRight);
    } else if (current_mode == 1 && ay >= swipe_threshold && ay * 2 >= ax * 3) {

        queue(dy < 0 ? Action::ScrollDown : Action::ScrollUp);
    }
    return false;
}

// Обработчики интерфейса откладывают действие до основного цикла, чтобы не менять экран из события LVGL.
void poll() {
    if (alarm_touch_pending && on_action) {
        alarm_touch_pending = false;
        on_action(Action::PauseSoundingAlarm);
    }
    if (snooze_pending && on_action && current_mode == 0) {
        snooze_pending = false;
        on_action(Action::CycleAlarmSnooze);
    }
    if (!action_pending || !on_action) return;
    const Action action = pending_action;
    action_pending = false;
    on_action(action);
}
}
#elif defined(BOARD_TDISPLAY_S3)
namespace ui_navigation {
namespace {
// Высота цифр как у дельты главного экрана; ширина вписывается в левую полосу.
void set_timer_text(const AlarmWidgets& view, const char* text, lv_color_t color) {
    lv_obj_t* label = view.timer;
    if (std::strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
        if (text[0]) {
            lv_obj_update_layout(label);
            lv_obj_set_style_transform_scale_x(label, 46 * 256 / lv_obj_get_width(label), 0);
            lv_obj_set_style_transform_scale_y(label, 256, 0);
        }
    }
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 24 - ui_layout::content_width() / 2, 22);
}
}
void attach(lv_obj_t* screen) {
    auto* view = register_screen(screen);
    if (!view) return;
    auto& alarm_label = view->label;
    auto& alarm_timer = view->timer;
    auto& alarm_slash = view->slash;
    alarm_label = lv_label_create(screen);
    lv_obj_set_style_text_font(alarm_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_transform_pivot_x(alarm_label, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(alarm_label, lv_pct(50), 0);
    lv_obj_set_style_transform_scale_x(alarm_label, 384, 0);
    lv_obj_set_style_transform_scale_y(alarm_label, 384, 0);
    lv_obj_set_style_text_align(alarm_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(alarm_label, 46);
    lv_obj_align(alarm_label, LV_ALIGN_LEFT_MID, 1, 0);
    lv_obj_remove_flag(alarm_label, LV_OBJ_FLAG_CLICKABLE);
    alarm_slash = lv_line_create(alarm_label);
    static const lv_point_precise_t slash_points[] = {{10, 25}, {36, 2}};
    lv_line_set_points(alarm_slash, slash_points, 2);
    lv_obj_set_style_line_width(alarm_slash, 2, 0);
    lv_obj_set_style_line_color(alarm_slash, lv_color_hex(0xFF0000), 0);
    lv_obj_remove_flag(alarm_slash, LV_OBJ_FLAG_CLICKABLE);
    alarm_timer = lv_label_create(screen);
    lv_obj_set_style_text_font(alarm_timer, &volkswagen_medium_36, 0);
    lv_obj_set_style_text_align(alarm_timer, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_transform_pivot_x(alarm_timer, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(alarm_timer, lv_pct(50), 0);
    lv_obj_remove_flag(alarm_timer, LV_OBJ_FLAG_CLICKABLE);
    const auto state = indicator_state;
    set_alarm_status(state.enabled, state.valid, state.sounding, state.available, state.remaining, 0, false, state.critical);
}
void init(Callback) {}
void update(bool, bool) {}
void set_alarm_status(bool enabled, bool valid, bool sounding, bool available,
                      uint32_t remaining, uint16_t, bool, bool critical) {
    remember_status(enabled, valid, sounding, available, remaining, critical);
    for (const auto& view : alarm_views) {
        auto* alarm_label = view.label;
        auto* alarm_timer = view.timer;
        auto* alarm_slash = view.slash;
        if (!alarm_label) continue;
        lv_obj_t* labels[] = {alarm_label, alarm_timer};
        for (auto* label : labels) {
            if (enabled) lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
        }
        const bool paused = enabled && available && remaining;
        char text[32];
        uint32_t color = 0x999999;
        if (!enabled) std::snprintf(text, sizeof(text), LV_SYMBOL_MUTE);
        else if (!available) {
            std::snprintf(text, sizeof(text), LV_SYMBOL_WARNING);
            color = 0xFF0000;
        } else if (remaining) {
            std::snprintf(text, sizeof(text), LV_SYMBOL_MUTE);
            color = 0xFF0000;
        } else {
            std::snprintf(text, sizeof(text), LV_SYMBOL_VOLUME_MAX);
            color = sounding ? (critical ? 0xFF0000 : 0xFFD166) : valid ? 0x00FF00 : 0x999999;
        }

        // Перечёркнутый значок появляется сразу при локальной или принятой по LAN паузе.
        if (paused) lv_obj_remove_flag(alarm_slash, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(alarm_slash, LV_OBJ_FLAG_HIDDEN);
        if (std::strcmp(lv_label_get_text(alarm_label), text) != 0) lv_label_set_text(alarm_label, text);
        lv_obj_set_style_text_color(alarm_label, lv_color_hex(color), 0);
        // При паузе значок и оставшиеся минуты расположены друг над другом.
        lv_obj_align(alarm_label, LV_ALIGN_LEFT_MID, 1, paused ? -20 : 0);
        char minutes[16] = {};
        // Как на Core: только минуты, неполная минута округляется вверх.
        if (paused) std::snprintf(minutes, sizeof(minutes), "%lu",
            (unsigned long)(remaining / 60 + (remaining % 60 != 0)));
        set_timer_text(view, minutes, lv_color_hex(color));
    }
}
bool feed_touch(bool, int16_t, int16_t) { return false; }
void poll() {}
}
#endif
