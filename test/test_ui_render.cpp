// Runs the production UI and LVGL renderer; only clock and LCD transport are emulated.
#if defined(UI_RENDER_HOST)
#include "ui_main.h"
#include "ui_clock.h"
#include "ui_navigation.h"
#include "ui_settings.h"
#include "ui_layout.h"
#include "ui_ns_view.h"
#include "ui_logs.h"
#include "ui_overlay.h"
#include "gfx/display_buffers.h"
#include "glucose_display.h"
#include "nightscout_alarm_state.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>

namespace {
uint32_t ticks;
#if LV_MEM_POOL_EXPAND_SIZE > 0
alignas(8) unsigned char extra_pool[LV_MEM_POOL_EXPAND_SIZE];
#endif
constexpr int screen_height =
#if defined(BOARD_USES_M5UNIFIED)
    240;
#else
    170;
#endif
uint16_t draw_buffers[gfx::display_buffers::count][320 * gfx::display_buffers::lines];
uint16_t framebuffer[320 * screen_height];
unsigned flushes;
unsigned render_errors;

void flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
    const int width = area->x2 - area->x1 + 1;
    for (int y = area->y1; y <= area->y2; ++y) {
        std::memcpy(&framebuffer[y * 320 + area->x1], pixels, width * sizeof(uint16_t));
        pixels += width * sizeof(uint16_t);
    }
    ++flushes;
    lv_display_flush_ready(display);
}

void advance(uint32_t duration) {
    while (duration) {
        const uint32_t step = duration < 10 ? duration : 10;
        ticks += step;
        duration -= step;
        lv_timer_handler();
    }
}

void screenshot(const char* path) {
    FILE* out = std::fopen(path, "wb");
    if (!out) std::abort();
    std::fprintf(out, "P6\n320 %d\n255\n", screen_height);
    for (uint16_t pixel : framebuffer) {
        unsigned char rgb[] = {
            static_cast<unsigned char>(((pixel >> 11) & 31) * 255 / 31),
            static_cast<unsigned char>(((pixel >> 5) & 63) * 255 / 63),
            static_cast<unsigned char>((pixel & 31) * 255 / 31)
        };
        std::fwrite(rgb, 1, sizeof(rgb), out);
    }
    std::fclose(out);
}

lv_obj_t* find_label(lv_obj_t* root, const char* text) {
    if (lv_obj_check_type(root, &lv_label_class) && std::strcmp(lv_label_get_text(root), text) == 0)
        return root;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        if (auto* result = find_label(lv_obj_get_child(root, i), text)) return result;
    return nullptr;
}

uint32_t rgb(lv_color_t color) { return lv_color_to_u32(color) & 0xFFFFFF; }
unsigned settings_updates;
void settings_update_callback() { ++settings_updates; }
bool check_settings_footer(lv_obj_t* screen, const char* output) {
    ui_settings_set_update_callback(settings_update_callback);
    ui_settings_update_connection("NS-Monitior-Setup", "12345678", "http://192.168.4.1/");
#if defined(BOARD_M5CORE_S3)
    const char* text = "Прошивка 1.1.4 / новая 1.1.5\nОбновить: нажмите здесь";
#elif defined(BOARD_M5STACK)
    const char* text = "Прошивка 1.1.4 / новая 1.1.5\nОбновить: держите кнопку 1 (A) 6 сек.";
#else
    const char* text = "Прошивка 1.1.4 / новая 1.1.5\nОбновить: держите BOOT 6 сек.";
#endif
    ui_settings_set_firmware_info(text, false);
    lv_screen_load(screen); advance(600);
    auto* label = find_label(screen, text);
    if (!label || rgb(lv_obj_get_style_text_color(label, LV_PART_MAIN)) != 0xFFFFFF) return false;
    auto* footer = lv_obj_get_parent(label);
    if (lv_obj_get_y(footer) < 130 || lv_obj_get_y(footer) + lv_obj_get_height(footer) != screen_height) return false;
    unsigned white_pixels = 0;
    for (int y = lv_obj_get_y(footer); y < screen_height; ++y)
        for (int x = 0; x < 320; ++x) if (framebuffer[y * 320 + x] == 0xFFFF) ++white_pixels;
    if (white_pixels < 20) return false; // Catch failed draw layers, not just label metadata.
#if defined(BOARD_M5CORE_S3)
    settings_updates = 0;
    lv_obj_send_event(footer, LV_EVENT_CLICKED, nullptr);
    if (settings_updates != 1) return false;
    ui_settings_set_firmware_info(text, true);
    lv_obj_send_event(footer, LV_EVENT_CLICKED, nullptr);
    if (settings_updates != 1) return false;
    ui_settings_set_firmware_info(text, false);
#endif
    if (output) {
        char path[256]; std::snprintf(path, sizeof(path), "%s/settings-firmware.ppm", output); screenshot(path);
    }
    ui_settings_set_firmware_info("Прошивка 1.1.4\nЗагрузка: 50%. Не отключайте питание.", true);
    advance(300);
    if (!lv_obj_has_state(footer, LV_STATE_DISABLED) || lv_mem_test() != LV_RESULT_OK) return false;
    std::puts("PASS: settings firmware footer, native dimensions, update button and busy guard");
    return true;
}

bool check_delta_colors(lv_obj_t* screens[2], const char* output) {
    struct Example { float value; const char* text; uint32_t color; };
    const Example examples[] = {
        {0.0f, "+0.0", 0x00FF00}, {-0.01f, "+0.0", 0x00FF00},
        {0.2f, "+0.2", 0x00FF00}, {-0.2f, "-0.2", 0x00FF00},
        {0.3f, "+0.3", 0xFFFF00}, {-0.3f, "-0.3", 0xFFFF00},
        {0.5f, "+0.5", 0xFFFF00}, {-0.5f, "-0.5", 0xFFFF00},
        {0.6f, "+0.6", 0xFF0000}, {-0.6f, "-0.6", 0xFF0000},
        {0.7f, "+0.7", 0xFF0000}, {-0.7f, "-0.7", 0xFF0000},
        {0.28f, "+0.3", 0xFFFF00}, {-0.28f, "-0.3", 0xFFFF00},
        {0.58f, "+0.6", 0xFF0000}, {-0.58f, "-0.6", 0xFF0000},
        {std::numeric_limits<float>::quiet_NaN(), "--", 0xC8C8C8},
        {std::numeric_limits<float>::infinity(), "--", 0xC8C8C8}
    };
    NightscoutData data;
    data.ok = true;
    data.sgv_mmol = 3.0f; // A red glucose zone must not force the delta to red.
    data.iob = 1.0f;
    data.cob = 20.0f;
    data.batteryPct = 80;
    data.update_time_ms = uint64_t(std::time(nullptr)) * 1000;
    const float bounds[] = {3.5f, 4.5f, 7.5f, 9.5f};
    std::memcpy(data.sgvBounds, bounds, sizeof(bounds));
    for (int screen = 0; screen < 2; ++screen) {
        lv_screen_load(screens[screen]);
        for (unsigned index = 0; index < sizeof(examples) / sizeof(examples[0]); ++index) {
            const auto& example = examples[index];
            data.delta_mmol = example.value;
            const auto view = ns_make_view(data);
            if (std::strcmp(view.delta, example.text) || rgb(view.deltaCol) != example.color) {
                std::printf("Delta view mismatch at case %u: %s color=%06lX\n", index, view.delta,
                            (unsigned long)rgb(view.deltaCol));
                return false;
            }
            if (screen) clock_update_full(data);
            else main_update_full(data);
            auto* label = find_label(screens[screen], example.text);
            if (!label || rgb(lv_obj_get_style_text_color(label, LV_PART_MAIN)) != example.color) {
                std::printf("Delta label mismatch on screen %d at case %u\n", screen, index);
                return false;
            }
            advance(250);
            if (output && (index == 2 || index == 4 || index == 8)) {
                char path[256];
                std::snprintf(path, sizeof(path), "%s/delta-screen-%d-case-%u.ppm", output, screen, index);
                screenshot(path);
            }
        }
    }
    // At exactly 15 minutes and without a usable measurement time, the delta is grey.
    data.delta_mmol = 0.7f;
    data.update_time_ms = uint64_t(std::time(nullptr) - 900) * 1000;
    auto view = ns_make_view(data);
    if (std::strcmp(view.delta, "--") || rgb(view.deltaCol) != 0x787878) return false;
    data.update_time_ms = 0;
    view = ns_make_view(data);
    if (std::strcmp(view.delta, "--") || rgb(view.deltaCol) != 0x787878) return false;
    data.update_time_ms = uint64_t(std::time(nullptr)) * 1000;
    data.stale15 = true;
    view = ns_make_view(data);
    if (std::strcmp(view.delta, "--") || rgb(view.deltaCol) != 0x787878) return false;
    std::puts("PASS: delta colors, sign, rounding, missing/stale data on main and clock screens");
    return true;
}

bool check_firmware_notice(lv_obj_t* screens[2], const char* output) {
    NightscoutData data;
    data.ok = true; data.sgv_mmol = 4.6f; data.delta_mmol = -0.2f;
    data.iob = 9.77f; data.cob = 40; data.batteryPct = 78;
    data.update_time_ms = uint64_t(std::time(nullptr) - 120) * 1000;
    const float bounds[] = {3.5f, 4.5f, 7.5f, 9.5f};
    std::memcpy(data.sgvBounds, bounds, sizeof(bounds));
    std::strcpy(data.trend, "Flat");
    for (int index = 0; index < 2; ++index) {
        auto* label = find_label(screens[index], "обновите прошивку");
        if (!label || !lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) return false;
        lv_screen_load(screens[index]);
        if (index) { clock_set_update_available(true); clock_update_full(data); }
        else { main_set_update_available(true); main_update_full(data); }
        advance(600);
        if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)
            || rgb(lv_obj_get_style_text_color(label, LV_PART_MAIN)) != 0xFFFFFF) return false;
        if (lv_display_get_horizontal_resolution(nullptr) != 320
            || lv_display_get_vertical_resolution(nullptr) != screen_height) return false;
        if (output) {
            char path[256];
            std::snprintf(path, sizeof(path), "%s/firmware-notice-%s.ppm", output, index ? "clock" : "main");
            screenshot(path);
            if (!index) {
                data.sgv_mmol = 1.1f;
                main_update_full(data); advance(600);
                std::snprintf(path, sizeof(path), "%s/firmware-notice-low.ppm", output);
                screenshot(path);
                data.sgv_mmol = 4.6f;
            }
        }
        if (index) clock_set_update_available(false);
        else main_set_update_available(false);
        if (!lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) return false;
        if (lv_mem_test() != LV_RESULT_OK) return false;
    }
    std::puts("PASS: white update notice, hidden/current state, both screens and native display size");
    return true;
}

bool check_server_glucose(lv_obj_t* screens[2]) {
    struct Example { float mgdl; double scaled; const char* server; const char* normalized; };
    const float missing = std::numeric_limits<float>::quiet_NaN();
    const Example examples[] = {
        {84, 4.64, "4.6", "4.7"}, {77, 4.25, "4.3", "4.3"},
        {79, 4.35, "4.4", "4.4"}, {145, 8.1, "8.1", "8.0"},
        {84, missing, "4.7", "4.7"}, {84, 84, "4.7", "4.7"}, {63, 3.5, "3.5", "3.5"}
    };
    NightscoutData data;
    data.ok = true;
    data.update_time_ms = uint64_t(std::time(nullptr)) * 1000;
    const float bounds[] = {ns_alarm::mgdl_to_mmol(63), ns_alarm::mgdl_to_mmol(72),
                            ns_alarm::mgdl_to_mmol(180), ns_alarm::mgdl_to_mmol(216)};
    std::memcpy(data.sgvBounds, bounds, sizeof(bounds));
    std::strcpy(data.trend, "Flat");
    for (const auto& example : examples) {
        data.sgv_mmol = ns_alarm::mgdl_to_mmol(example.mgdl);
        data.sgv_display_mmol = glucose_display::server_mmol(example.scaled, example.mgdl);
        auto raw_data = data; raw_data.sgv_display_mmol = missing;
        const auto view = ns_make_view(data);
        const auto raw_view = ns_make_view(raw_data);
        const char* expected =
#if defined(BOARD_M5CORE_S3)
            example.server;
#else
            example.normalized;
#endif
        if (std::strcmp(view.sgv, expected) || rgb(view.zoneCol) != rgb(raw_view.zoneCol)) return false;
        for (int i = 0; i < 2; ++i) {
            lv_screen_load(screens[i]);
            if (i) clock_update_full(data); else main_update_full(data);
            advance(300);
            if (!find_label(screens[i], expected)) return false;
        }
        if (data.sgv_mmol != raw_data.sgv_mmol) return false;
    }
    if (rgb(ns_make_view(data).zoneCol) != 0xFF0000
        || ns_alarm::classify(data.sgv_mmol, 0, bounds) != ns_alarm::Kind::UrgentLow) return false;
    data.update_time_ms -= 16 * 60 * 1000;
    if (std::strcmp(ns_make_view(data).sgv, "--")) return false;
    data.update_time_ms = uint64_t(std::time(nullptr)) * 1000;
    data.ok = false;
    if (std::strcmp(ns_make_view(data).sgv, "--")) return false;
    std::puts("PASS: CoreS3 server glucose on both screens, native mmol rounding, fallbacks and unchanged alarm boundaries");
    return true;
}

#if defined(BOARD_USES_M5UNIFIED)
unsigned indicator_clicks;
void record_indicator_click(ui_navigation::Action action) {
    if (action == ui_navigation::Action::CycleAlarmSnooze) ++indicator_clicks;
}
#endif

bool check_alarm_animation(lv_obj_t* screens[2], const char* output) {
    NightscoutData data;
    data.ok = true; data.sgv_mmol = 4.6f; data.delta_mmol = -0.2f;
    data.iob = 9.77f; data.cob = 40; data.batteryPct = 78;
    data.update_time_ms = uint64_t(std::time(nullptr) - 120) * 1000;
    const float bounds[] = {3.5f, 4.5f, 7.5f, 9.5f};
    std::memcpy(data.sgvBounds, bounds, sizeof(bounds));
    std::strcpy(data.trend, "Flat");
    main_update_full(data); clock_update_full(data);
    ui_navigation::set_alarm_status(true, true, false, true, 300, 5);
    if (find_label(lv_layer_top(), LV_SYMBOL_MUTE) || find_label(lv_layer_top(), "5")) return false;
    lv_obj_t* items[2][3];
    for (int i = 0; i < 2; ++i) {
        items[i][0] = find_label(screens[i], LV_SYMBOL_MUTE);
        items[i][1] = find_label(screens[i], "5");
        if (!items[i][0] || !items[i][1]) return false;
        items[i][2] = lv_obj_get_child(items[i][0], 0); // Red mute slash.
        if (!items[i][2]) return false;
        lv_obj_update_layout(screens[i]);
#if defined(BOARD_USES_M5UNIFIED)
        auto* bar = lv_obj_get_parent(lv_obj_get_parent(items[i][0]));
        if (lv_obj_get_parent(bar) != screens[i] || lv_obj_get_y(bar) != 196
            || lv_obj_get_height(bar) != 44) return false;
#else
        if (lv_obj_get_parent(items[i][0]) != screens[i]
            || lv_obj_get_parent(items[i][1]) != screens[i]) return false;
#endif
    }
    lv_screen_load(screens[0]); advance(300);
    for (int direction = 0; direction < 2; ++direction) {
        int relative_x[2][3], relative_y[2][3];
        for (int i = 0; i < 2; ++i) {
            lv_obj_update_layout(screens[i]);
            lv_area_t screen_area; lv_obj_get_coords(screens[i], &screen_area);
            for (int j = 0; j < 3; ++j) {
                lv_area_t area; lv_obj_get_coords(items[i][j], &area);
                relative_x[i][j] = area.x1 - screen_area.x1;
                relative_y[i][j] = area.y1 - screen_area.y1;
            }
        }
        lv_screen_load_anim(screens[1 - direction], direction ? LV_SCR_LOAD_ANIM_MOVE_RIGHT : LV_SCR_LOAD_ANIM_MOVE_LEFT,
                            240, 0, false);
        advance(100);
        for (int i = 0; i < 2; ++i) {
            lv_area_t screen_area; lv_obj_get_coords(screens[i], &screen_area);
            if (screen_area.x1 == 0 || screen_area.x1 <= -320 || screen_area.x1 >= 320) return false;
            for (int j = 0; j < 3; ++j) {
                lv_area_t area; lv_obj_get_coords(items[i][j], &area);
                if (area.x1 - screen_area.x1 != relative_x[i][j]
                    || area.y1 - screen_area.y1 != relative_y[i][j]) return false;
            }
        }
        // Both views receive the current countdown, including the outgoing screen.
        ui_navigation::set_alarm_status(true, true, false, true, 65, 0);
        if (!find_label(screens[0], "2") || !find_label(screens[1], "2")) return false;
        advance(40);
        if (output) {
            char path[256];
            std::snprintf(path, sizeof(path), "%s/alarm-slide-%d.ppm", output, direction);
            screenshot(path);
        }
        advance(300);
        if (lv_screen_active() != screens[1 - direction]) return false;
    }
#if defined(BOARD_USES_M5UNIFIED)
    indicator_clicks = 0;
    ui_navigation::init(record_indicator_click);
    for (int i = 0; i < 2; ++i) {
        lv_screen_load(screens[i]); advance(30);
        lv_obj_send_event(lv_obj_get_parent(items[i][0]), LV_EVENT_CLICKED, nullptr);
        ui_navigation::poll();
        if (indicator_clicks != unsigned(i + 1)) return false;
    }
    ui_navigation::init(nullptr);
#endif
    lv_screen_load(screens[0]);
    ui_navigation::set_alarm_status(true, true, false, true, 0, 0);
    std::puts("PASS: per-screen speaker/timer/slash follow both slide animations; countdown and clicks stay synchronized");
    return true;
}

#if defined(BOARD_M5CORE_S3)
unsigned navigation_actions;
ui_navigation::Action last_navigation_action;

void record_navigation_action(ui_navigation::Action action) {
    ++navigation_actions;
    last_navigation_action = action;
}

bool check_alarm_touch() {
    using namespace ui_navigation;
    init(record_navigation_action);
    // Include the screen edges and the usual snooze button in all screen modes.
    const int16_t points[][2] = {{0, 0}, {319, 239}, {160, 220}, {160, 100}};
    for (int mode = 0; mode < 3; ++mode) {
        for (const auto& point : points) {
            update(mode == 1, mode == 2);
            set_alarm_status(true, true, true, true, 0, 0);
            navigation_actions = 0;
            if (!feed_touch(true, point[0], point[1])) return false;
            // Pending emergency input survives a screen-mode change before poll().
            update(false, false);
            poll();
            if (navigation_actions != 1 || last_navigation_action != Action::PauseSoundingAlarm)
                return false;

            set_alarm_status(true, true, false, true, 1800, 30);
            // Publishing the pause must not turn the rest of this contact into a swipe/click.
            if (!feed_touch(true, 20, 100) || !feed_touch(true, 300, 100)
                || !feed_touch(false, 300, 100)) return false;
            poll();
            if (navigation_actions != 1) return false;

            // A fresh contact after release uses the normal navigation immediately.
            if (feed_touch(true, 250, 100) || feed_touch(true, 50, 100)
                || feed_touch(false, 50, 100)) return false;
            poll();
            if (navigation_actions != 2 || last_navigation_action != Action::SwitchLeft)
                return false;
        }
    }
    update(true, false);
    feed_touch(true, 160, 150);
    feed_touch(true, 160, 20);
    feed_touch(false, 160, 20);
    poll();
    if (navigation_actions != 3 || last_navigation_action != Action::ScrollDown) return false;
    update(false, true);
    feed_touch(true, 250, 100);
    feed_touch(true, 50, 100);
    feed_touch(false, 50, 100);
    poll();
    if (navigation_actions != 3) return false;

    set_alarm_status(true, true, false, true, 0, 0);
    init(nullptr);
    std::puts("PASS: alarm touch anywhere, one pause per contact, normal gestures after release");
    return true;
}
#endif
}

bool getLocalTime(tm* info, uint32_t) {
    const time_t epoch = std::time(nullptr);
    *info = *std::localtime(&epoch);
    return true;
}
uint32_t millis() { return ticks; }

int main(int argc, char** argv) {
    std::setbuf(stdout, nullptr);
    lv_init();
    lv_log_register_print_cb([](lv_log_level_t level, const char* text) {
        std::fputs(text, stdout);
        if (level >= LV_LOG_LEVEL_ERROR || std::strstr(text, "No memory")
            || std::strstr(text, "Allocating layer buffer failed")) {
            ++render_errors;
            lv_mem_monitor_t memory; lv_mem_monitor(&memory);
            std::printf("Render failure: free=%lu largest=%lu\n", (unsigned long)memory.free_size,
                        (unsigned long)memory.free_biggest_size);
        }
    });
#if LV_MEM_POOL_EXPAND_SIZE > 0
    if (!lv_mem_add_pool(extra_pool, sizeof(extra_pool))) return 2;
    // A wider glucose label needs a contiguous ARGB buffer larger than 64 KiB.
    void* large_layer = lv_malloc(128 * 1024);
    if (!large_layer) return 4;
    lv_free(large_layer);
#endif
    // Emulate memory retained by inactive screens and exercise fragmentation pressure.
    if (argc > 2 && !lv_malloc(std::strtoul(argv[2], nullptr, 10))) return 6;
    lv_tick_set_cb([]() -> uint32_t { return ticks; });
    auto* display = lv_display_create(320, screen_height);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw_buffers[0],
                           gfx::display_buffers::double_buffered ? draw_buffers[1] : nullptr,
                           sizeof(draw_buffers[0]), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    auto* logs_screen = ui_logs_create();
    static LogBuffer log_buffer;
    ui_logs_set_buffer(&log_buffer);
    auto* main_screen = ui_main_create();
    auto* clock_screen = ui_clock_create();
    auto* settings_screen = ui_settings_create();
    ui_settings_update_connection("NS-Monitior-Setup", "12345678", "http://192.168.4.1/");
    BrightnessOverlay brightness;
    brightness.init(lv_layer_top());
    lv_mem_monitor_t initial_memory;
    lv_mem_monitor(&initial_memory);
    std::printf("Before rendering: pool=%lu free=%lu largest=%lu\n", (unsigned long)LV_MEM_SIZE,
                (unsigned long)initial_memory.free_size, (unsigned long)initial_memory.free_biggest_size);
    // Keep every production screen alive, including the full log history and QR codes.
    for (unsigned i = 0; i < 120; ++i) {
        char line[150];
        std::snprintf(line, sizeof(line), "Log %u: short message", i);
        log_buffer.addWithTs(i % 3 ? LogLevel::Info : LogLevel::Error, i, false, line);
    }
    lv_screen_load(logs_screen); ui_logs_refresh(); advance(500);
    bool covers_bottom = false;
    auto* log_root = lv_obj_get_child(logs_screen, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(log_root); ++i) {
        auto* label = lv_obj_get_child(log_root, i);
        if (!lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) {
            lv_area_t area; lv_obj_get_coords(label, &area);
            if (area.y2 >= screen_height - 14) covers_bottom = true;
        }
    }
    if (!covers_bottom) return 16; // Too few labels would leave the bottom of the log blank.
    for (int i = 0; i < 12; ++i) { ui_logs_scroll_page(-1); advance(140); }
    for (int i = 0; i < 12; ++i) { ui_logs_scroll_page(1); advance(140); }
    for (unsigned i = 120; i < 240; ++i) {
        char line[150];
        std::snprintf(line, sizeof(line), "Log %u: A long diagnostic message with wrapped lines, HTTP -1 / TLS -32512 and details for scrolling.", i);
        log_buffer.addWithTs(LogLevel::Error, i, false, line);
    }
    ui_logs_refresh(); advance(500);
    if (log_buffer.count() != app_constants::log_capacity || lv_mem_test() != LV_RESULT_OK) return 15;
    if (argc > 1) {
        char path[256]; std::snprintf(path, sizeof(path), "%s/logs-memory.ppm", argv[1]); screenshot(path);
    }
    lv_mem_monitor_t startup_memory;
    lv_mem_monitor(&startup_memory);
    std::printf("All screens retained: pool=%lu free=%lu largest=%lu draw=%lu bytes\n",
                (unsigned long)LV_MEM_SIZE, (unsigned long)startup_memory.free_size,
                (unsigned long)startup_memory.free_biggest_size, (unsigned long)sizeof(draw_buffers));
    brightness.show(100, 2000);
    ui_navigation::init(nullptr);
    ui_navigation::update(false, false);
#if defined(BOARD_USES_M5UNIFIED)
    if (ui_layout::content_height() != 196
        || lv_obj_get_style_pad_bottom(main_screen, LV_PART_MAIN) != 44
        || lv_obj_get_style_pad_bottom(clock_screen, LV_PART_MAIN) != 44) return 8;
    ui_navigation::set_alarm_status(true, true, false, true, 0, 0);
    if (!find_label(main_screen, LV_SYMBOL_VOLUME_MAX) || !find_label(clock_screen, LV_SYMBOL_VOLUME_MAX)) return 9;
    ui_navigation::set_alarm_status(true, true, false, true, 300, 5);
    if (!find_label(main_screen, LV_SYMBOL_MUTE) || !find_label(clock_screen, LV_SYMBOL_MUTE)
        || !find_label(main_screen, "5") || !find_label(clock_screen, "5")) return 10;
    lv_screen_load(main_screen);
    const uint32_t pauses[] = {300, 7200, 1};
    for (uint32_t seconds : pauses) {
        ui_navigation::set_alarm_status(true, true, false, true, seconds, 0);
        advance(250);
        if (argc > 1) {
            char filename[256];
            std::snprintf(filename, sizeof(filename), "%s/alarm-pause-%lu.ppm", argv[1],
                          (unsigned long)seconds);
            screenshot(filename);
        }
    }
    ui_navigation::set_alarm_status(true, true, false, true, 0, 0);
#endif
#if defined(BOARD_M5CORE_S3)
    if (!check_alarm_touch()) return 11;
#endif
    lv_obj_t* screens[] = {main_screen, clock_screen};
    if (!check_server_glucose(screens)) return 18;
    if (!check_alarm_animation(screens, argc > 1 ? argv[1] : nullptr)) return 13;
    if (!check_delta_colors(screens, argc > 1 ? argv[1] : nullptr)) return 7;
    if (!check_firmware_notice(screens, argc > 1 ? argv[1] : nullptr)) return 12;
    main_set_update_available(true);
    clock_set_update_available(true);
    NightscoutData data;
    data.ok = true;
    data.iob = 1.25f;
    data.cob = 20;
    data.update_time_ms = uint64_t(std::time(nullptr)) * 1000;
    const float bounds[] = {3.5f, 4.5f, 7.5f, 9.5f};
    std::memcpy(data.sgvBounds, bounds, sizeof(bounds));
    const char* trends[] = {"Flat", "FortyFiveUp", "SingleUp", "DoubleUp", "TripleUp",
                            "FortyFiveDown", "SingleDown", "DoubleDown", "TripleDown", "None"};
    constexpr uint32_t frame_ms = 250;
    // Four full glucose sweeps per screen, including preemption of 300 ms animations.
    for (int screen = 0; screen < 2; ++screen) {
        lv_screen_load(screen ? clock_screen : main_screen);
        size_t free_after_first_sweep = 0;
        for (unsigned index = 0; index <= 560; ++index) {
            const unsigned glucose_step = index % 140;
            data.sgv_mmol = float(30 + (glucose_step <= 70 ? glucose_step : 140 - glucose_step)) / 10;
            data.delta_mmol = glucose_step < 70 ? 0.1f : -0.1f;
            const unsigned battery_step = index % 40;
            data.batteryPct = 5 * int(battery_step <= 20 ? battery_step : 40 - battery_step);
            std::snprintf(data.trend, sizeof(data.trend), "%s", trends[index % 10]);
            if (index % 20 == 0) std::printf("screen=%d frame=%u glucose=%.1f trend=%s\n",
                screen, index, data.sgv_mmol, data.trend);
            if (screen) clock_update_full(data);
            else main_update_full(data);
            advance(frame_ms);
            if (lv_mem_test() != LV_RESULT_OK) return 3;
            if (index && index % 140 == 0) {
                lv_mem_monitor_t memory;
                lv_mem_monitor(&memory);
                std::printf("sweep=%u free=%lu largest=%lu\n", index / 140,
                    (unsigned long)memory.free_size, (unsigned long)memory.free_biggest_size);
                if (!free_after_first_sweep) free_after_first_sweep = memory.free_size;
                // Allow one animation node of timing variation, but no per-frame memory leak.
                else if (memory.free_size + 256 < free_after_first_sweep) return 5;
            }
            if (argc > 1 && (index == 0 || index == 2 || index == 5
                    || index == 28 || index == 70 || index == 140)) {
                char filename[256];
                std::snprintf(filename, sizeof(filename), "%s/screen-%d-frame-%u.ppm", argv[1], screen, index);
                screenshot(filename);
            }
        }
        lv_mem_monitor_t memory;
        lv_mem_monitor(&memory);
        std::printf("screen=%d free=%lu largest=%lu flushes=%u\n", screen,
            (unsigned long)memory.free_size, (unsigned long)memory.free_biggest_size, flushes);
    }
    if (!check_settings_footer(settings_screen, argc > 1 ? argv[1] : nullptr)) return 14;
    if (render_errors) return 17;
    std::puts("PASS: production UI rendered all glucose values and Nightscout trends");
}
#endif
