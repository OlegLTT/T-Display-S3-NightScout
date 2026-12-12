#pragma once
#include "ui_layout.h"
#include "fonts.h"

namespace ui_firmware_notice {
inline lv_obj_t* create(lv_obj_t* screen, bool clock = false) {
    auto* label = lv_label_create(screen);
    lv_label_set_text(label, "обновите прошивку");
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
#if defined(BOARD_M5STACK)
    // Native 12 px text avoids a full ARGB transform layer on the small internal heap.
    lv_obj_set_style_text_font(label, &corporate_s_w10_12, 0);
#else
    lv_obj_set_style_text_font(label, &comfortaa_bold_18, 0);
    // Reuse the Cyrillic font at 12 px and keep its right edge aligned to the age.
    lv_obj_set_style_transform_pivot_x(label, lv_pct(100), 0);
    lv_obj_set_style_transform_pivot_y(label, 0, 0);
    lv_obj_set_style_transform_scale_x(label, 171, 0);
    lv_obj_set_style_transform_scale_y(label, 171, 0);
#endif
#if defined(BOARD_USES_M5UNIFIED)
    constexpr int y = 24; // 320 x 240; the 44 px sound strip stays at the bottom.
#else
    constexpr int y = 16; // 320 x 170; above the large glucose digits.
#endif
    lv_obj_align(label, LV_ALIGN_TOP_RIGHT, clock ? -6 : 0, y + (clock ? 3 : 0));
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    return label;
}
inline void show(lv_obj_t* label, bool available) {
    if (!label || lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN) != available) return;
    if (available) lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
}
} // namespace ui_firmware_notice
