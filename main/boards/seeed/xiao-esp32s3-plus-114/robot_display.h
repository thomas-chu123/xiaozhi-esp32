#pragma once

#include <cstring>
#include "display/lcd_display.h"
#include "lvgl_theme.h"

namespace xiao114 {
#if CONFIG_USE_DEFAULT_MESSAGE_STYLE
class RobotDisplay : public SpiLcdDisplay {
    enum class Eyes { Open, Happy, Laughing, Curious, Sad, Crying, Angry, Wink, Sleep, Wide, Icon };
    Eyes eyes_ = Eyes::Open;

    static Eyes Lookup(const char* name) {
        static constexpr struct {
            const char* name;
            Eyes eyes;
        } expressions[] = {
            {"robot_2", Eyes::Open},      {"neutral", Eyes::Open},     {"happy", Eyes::Happy},
            {"laughing", Eyes::Laughing}, {"funny", Eyes::Laughing},   {"silly", Eyes::Wink},
            {"sad", Eyes::Sad},           {"crying", Eyes::Crying},    {"angry", Eyes::Angry},
            {"thinking", Eyes::Curious},  {"confused", Eyes::Curious}, {"winking", Eyes::Wink},
            {"sleepy", Eyes::Sleep},      {"surprised", Eyes::Wide},   {"shocked", Eyes::Wide},
            {"loving", Eyes::Happy},      {"embarrassed", Eyes::Wink}, {"cool", Eyes::Wink},
            {"relaxed", Eyes::Happy},     {"delicious", Eyes::Happy},  {"kissy", Eyes::Wink},
            {"confident", Eyes::Wink},
        };
        for (const auto& entry : expressions) {
            if (strcmp(entry.name, name) == 0)
                return entry.eyes;
        }
        return Eyes::Icon;
    }

    void DrawEye(lv_layer_t* layer, int x, int y, int side) const {
        const auto white = lv_color_white();
        auto pill = [&](int dx, int dy, int w, int h, lv_color_t color) {
            lv_draw_rect_dsc_t rect;
            lv_draw_rect_dsc_init(&rect);
            rect.bg_color = color;
            rect.radius = LV_RADIUS_CIRCLE;
            int left = x + dx - w / 2;
            int top = y + dy - h / 2;
            lv_area_t area = {left, top, left + w - 1, top + h - 1};
            lv_draw_rect(layer, &rect, &area);
        };
        auto arc = [&](int dy, int start, int end) {
            lv_draw_arc_dsc_t dsc;
            lv_draw_arc_dsc_init(&dsc);
            dsc.center = {x, y + dy};
            dsc.color = white;
            dsc.radius = 24;
            dsc.width = 10;
            dsc.rounded = true;
            dsc.start_angle = start;
            dsc.end_angle = end;
            lv_draw_arc(layer, &dsc);
        };

        switch (eyes_) {
            case Eyes::Happy:
                arc(11, 195, 345);
                break;
            case Eyes::Laughing:
                arc(5, 190, 350);
                pill(0, 14, 32, 5, white);
                break;
            case Eyes::Curious:
                if (side < 0) {
                    pill(0, 6, 34, 22, white);
                } else {
                    pill(0, -2, 40, 42, white);
                    pill(-5, -6, 12, 16, lv_color_black());
                }
                break;
            case Eyes::Sad:
            case Eyes::Crying:
                arc(-21, 30 + side * 18, 150 + side * 18);
                if (eyes_ == Eyes::Crying) {
                    pill(side * 11, 15, 8, 18, white);
                    pill(side * 11, 21, 12, 12, white);
                }
                break;
            case Eyes::Angry:
                arc(-14, 34 - side * 30, 146 - side * 30);
                break;
            case Eyes::Sleep:
                pill(0, 5, 42, 8, white);
                break;
            case Eyes::Wink:
                if (side > 0) {
                    arc(10, 200, 340);
                    break;
                }
                [[fallthrough]];
            case Eyes::Open:
            case Eyes::Wide: {
                int size = eyes_ == Eyes::Wide ? 48 : 38;
                pill(0, 0, size, size, white);
                break;
            }
            case Eyes::Icon:
                break;
        }
    }

    static void DrawFace(lv_event_t* event) {
        auto self = static_cast<RobotDisplay*>(lv_event_get_user_data(event));
        if (self->eyes_ == Eyes::Icon)
            return;
        lv_area_t box;
        lv_obj_get_coords(self->emoji_box_, &box);
        int x = (box.x1 + box.x2 + 1) / 2;
        int y = (box.y1 + box.y2 + 1) / 2;
        auto layer = lv_event_get_layer(event);
        self->DrawEye(layer, x - 35, y, -1);
        self->DrawEye(layer, x + 35, y, 1);
    }

    // Asset refresh can replace both the palette and the background image.
    static LvglTheme* MonochromeTheme() {
        auto theme = LvglThemeManager::GetInstance().GetTheme("dark");
        theme->set_background_image(nullptr);
        theme->set_background_color(lv_color_black());
        theme->set_text_color(lv_color_white());
        theme->set_low_battery_color(lv_color_black());
        return theme;
    }

public:
    using SpiLcdDisplay::SpiLcdDisplay;

    void SetupUI() override {
        if (setup_ui_called_)
            return;
        current_theme_ = MonochromeTheme();
        SpiLcdDisplay::SetupUI();
        DisplayLockGuard lock(this);
        lv_obj_set_size(emoji_box_, width_, 63);
        lv_obj_set_style_radius(emoji_box_, 0, 0);
        lv_obj_center(emoji_label_);
        lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(emoji_box_, DrawFace, LV_EVENT_DRAW_MAIN, this);
        lv_obj_set_style_text_align(chat_message_label_, LV_TEXT_ALIGN_LEFT, 0);
#if !CONFIG_USE_MULTILINE_CHAT_MESSAGE
        lv_obj_set_height(bottom_bar_, 36);
#endif
    }

    void SetTheme(Theme*) override {
        DisplayLockGuard lock(this);
        SpiLcdDisplay::SetTheme(MonochromeTheme());
    }

    bool SetEmotion(const char* name) override {
        if (!name || !emoji_box_)
            return false;
        Eyes next = Lookup(name);
        DisplayLockGuard lock(this);
        if (next == Eyes::Icon) {
            if (!SpiLcdDisplay::SetEmotion(name))
                return false;
        } else {
            gif_controller_.reset();
            lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        }
        eyes_ = next;
        lv_obj_invalidate(emoji_box_);
        return true;
    }
};
#else
using RobotDisplay = SpiLcdDisplay;
#endif
}  // namespace xiao114
