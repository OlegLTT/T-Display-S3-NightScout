// Навигация и индикация тревоги: нижняя строка M5Stack/CoreS3 и индикатор T-Display.
#pragma once

#include <cstdint>
#include <lvgl.h>

namespace ui_navigation {
enum class Action { SwitchLeft, SwitchRight, ScrollUp, ScrollDown, CycleAlarmSnooze, PauseSoundingAlarm };
using Callback = void (*)(Action);

void init(Callback callback);
// Each display screen owns its indicator, so it travels with screen animations.
void attach(lv_obj_t* screen);
void update(bool logs_active, bool portal_active);
void set_alarm_status(bool enabled, bool valid, bool sounding, bool audio_available,
                      uint32_t remaining_seconds, uint16_t snooze_minutes, bool missing = false, bool critical = false);

// true: касание тревоги поглощено до отпускания и не должно передаваться LVGL.
bool feed_touch(bool pressed, int16_t x, int16_t y);
void poll();
}
