#pragma once

#include "trend_arrow_geometry.h"
#include <lvgl.h>
#include <cmath>

// Одна анимация управляет всей группой, сохраняя расстояние между стрелками.
class TrendArrows {
public:
    void create(lv_obj_t* parent, const trend_arrow::Geometry& geometry,
                int center_x, int center_y, lv_color_t color) {
        geometry_ = geometry;
        center_x_ = center_x;
        center_y_ = center_y;
        const int tip = 2 * geometry.half_length;
        const int pivot_y = geometry.half_head;
        points_[0] = {0, pivot_y};
        points_[1] = {tip, pivot_y};
        points_[2] = {tip - geometry.head_length, 0};
        points_[3] = {tip, pivot_y};
        points_[4] = {tip - geometry.head_length, 2 * pivot_y};
        for (int i = 0; i < 3; ++i) {
            auto& arrow = arrows_[i];
            arrow = lv_line_create(parent);
#if defined(BOARD_M5STACK)
            lv_line_set_points(arrow, direct_points_[i], 5);
            lv_obj_set_size(arrow, geometry.width, geometry.height);
#else
            lv_line_set_points(arrow, points_, 5);
#endif
            lv_obj_set_style_line_width(arrow, geometry.line_width, LV_PART_MAIN);
            lv_obj_set_style_line_rounded(arrow, true, LV_PART_MAIN);
            lv_obj_set_style_line_color(arrow, color, LV_PART_MAIN);
#if !defined(BOARD_M5STACK)
            lv_obj_set_style_transform_pivot_x(arrow, geometry.half_length, LV_PART_MAIN);
            lv_obj_set_style_transform_pivot_y(arrow, pivot_y, LV_PART_MAIN);
#endif
            lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
        }
    }

    void set_color(lv_color_t color) {
        for (auto* arrow : arrows_)
            if (arrow) lv_obj_set_style_line_color(arrow, color, LV_PART_MAIN);
    }

    void set(int angle_deg, int count, uint32_t duration_ms) {
        const int target = trend_arrow::normalize(angle_deg * 10);
        count = trend_arrow::limit_count(count);
        if (target == target10_ && count == count_) return;
        lv_anim_del(this, animate);
        target10_ = target;
        count_ = count;
        const int delta = trend_arrow::rotation_delta(angle10_, target);
        if (!count || !delta || !duration_ms) {
            render(count ? target : angle10_);
            return;
        }
        lv_anim_t animation;
        lv_anim_init(&animation);
        lv_anim_set_var(&animation, this);
        lv_anim_set_exec_cb(&animation, animate);
        lv_anim_set_time(&animation, duration_ms);
        lv_anim_set_values(&animation, angle10_, angle10_ + delta);
        lv_anim_set_path_cb(&animation, lv_anim_path_ease_in_out);
        lv_anim_start(&animation);
    }

private:
    trend_arrow::Geometry geometry_{};
    lv_point_precise_t points_[5]{};
#if defined(BOARD_M5STACK)
    lv_point_precise_t direct_points_[3][5]{};
#endif
    lv_obj_t* arrows_[3]{};
    int center_x_ = 0, center_y_ = 0;
    int angle10_ = 0, target10_ = 0, count_ = 0;

    static void animate(void* group, int32_t angle10) {
        static_cast<TrendArrows*>(group)->render(angle10);
    }

    void render(int angle10) {
        angle10_ = trend_arrow::normalize(angle10);
        const float radians = float(angle10_) * 3.14159265358979323846f / 1800;
        const auto frame = trend_arrow::frame(geometry_, count_, std::cos(radians), std::sin(radians));
#if defined(BOARD_M5STACK)
        const float cosine = std::cos(radians), sine = std::sin(radians);
        const float scale = float(frame.scale) / 256;
#endif
        for (int i = 0; i < 3; ++i) {
            if (!arrows_[i]) continue;
            if (i >= count_) { lv_obj_add_flag(arrows_[i], LV_OBJ_FLAG_HIDDEN); continue; }
#if defined(BOARD_M5STACK)
            // Rotate the polyline itself: three transformed widgets otherwise need
            // three full ARGB buffers concurrently on the ESP32 without PSRAM.
            for (int point = 0; point < 5; ++point) {
                const float x = (points_[point].x - geometry_.half_length) * scale;
                const float y = (points_[point].y - geometry_.half_head) * scale;
                direct_points_[i][point] = {
                    geometry_.width / 2 + frame.x[i] + trend_arrow::round_pixel(x * cosine - y * sine),
                    geometry_.height / 2 + frame.y[i] + trend_arrow::round_pixel(x * sine + y * cosine)
                };
            }
            lv_line_set_points(arrows_[i], direct_points_[i], 5);
            lv_obj_set_pos(arrows_[i], center_x_ - geometry_.width / 2, center_y_ - geometry_.height / 2);
            const int stroke = trend_arrow::round_pixel(geometry_.line_width * scale);
            lv_obj_set_style_line_width(arrows_[i], stroke > 0 ? stroke : 1, LV_PART_MAIN);
#else
            lv_obj_set_pos(arrows_[i], center_x_ + frame.x[i] - geometry_.half_length,
                           center_y_ + frame.y[i] - geometry_.half_head);
            lv_obj_set_style_transform_angle(arrows_[i], angle10_, LV_PART_MAIN);
            lv_obj_set_style_transform_scale_x(arrows_[i], frame.scale, LV_PART_MAIN);
            lv_obj_set_style_transform_scale_y(arrows_[i], frame.scale, LV_PART_MAIN);
#endif
            lv_obj_clear_flag(arrows_[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
};
