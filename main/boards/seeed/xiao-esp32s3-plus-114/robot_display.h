#pragma once

#include <algorithm>
#include <atomic>
#include <cstring>
#include "application.h"
#include "display/lcd_display.h"
#include "lvgl_theme.h"

namespace xiao114 {
#if CONFIG_USE_DEFAULT_MESSAGE_STYLE
class RobotDisplay : public SpiLcdDisplay {
    enum class Eyes { Open, Happy, Laughing, Curious, Sad, Crying, Angry, Wink, Sleep, Wide, Icon };
    Eyes eyes_ = Eyes::Open;

    lv_timer_t* blink_timer_ = nullptr;
    uint8_t blink_frame_ = 0;

    lv_timer_t* mouth_timer_ = nullptr;
    std::atomic<int> playback_level_{-1};
    uint32_t last_audio_tick_ = 0;
    int lip_gap_ = 0;
    bool speaking_ = false;

    static void UpdateLips(lv_timer_t* timer) {
        auto self = static_cast<RobotDisplay*>(lv_timer_get_user_data(timer));
        auto state = Application::GetInstance().GetDeviceState();
        bool speaking = state == kDeviceStateSpeaking || state == kDeviceStateNotifying;
        int level = self->playback_level_.exchange(-1, std::memory_order_relaxed);
        if (speaking != self->speaking_) {
            lv_timer_set_period(timer, speaking ? 33 : 100);
        } else if (!speaking) {
            return;
        }

        // Hold between PCM frames, then release even if the stream stalls.
        int gap = self->lip_gap_;
        if (!speaking) {
            gap = 0;
        } else if (level >= 0) {
            self->last_audio_tick_ = lv_tick_get();
            int target = level < 90 ? 0 : std::min(14, 2 + level / 180);
            gap = std::clamp(target, gap - 6, gap + 9);
        } else if (lv_tick_elaps(self->last_audio_tick_) > 90) {
            gap = std::max(0, gap - 5);
        }

        if (gap != self->lip_gap_ || speaking != self->speaking_) {
            self->lip_gap_ = gap;
            self->speaking_ = speaking;
            if (self->eyes_ != Eyes::Icon && lv_obj_is_visible(self->emoji_box_)) {
                lv_obj_invalidate(self->emoji_box_);
            }
        }
    }

    static void Blink(lv_timer_t* timer) {
        auto self = static_cast<RobotDisplay*>(lv_timer_get_user_data(timer));
        bool idle = self->eyes_ == Eyes::Open &&
                    Application::GetInstance().GetDeviceState() == kDeviceStateIdle &&
                    lv_obj_is_visible(self->emoji_box_);
        if (!idle && self->blink_frame_ == 0)
            return;

        self->blink_frame_ = idle ? (self->blink_frame_ + 1) % 4 : 0;
        static constexpr uint32_t delays[] = {0, 45, 80, 55};
        lv_timer_set_period(timer,
                            self->blink_frame_ ? delays[self->blink_frame_] : lv_rand(3000, 5500));
        lv_obj_invalidate(self->emoji_box_);
    }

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

    struct Pen {
        lv_layer_t* layer;
        int x, y;

        void Block(int dx, int dy, int w, int h, lv_color_t color = lv_color_white()) const {
            lv_draw_rect_dsc_t rect;
            lv_draw_rect_dsc_init(&rect);
            rect.bg_color = color;
            int left = x + dx - w / 2;
            int top = y + dy - h / 2;
            lv_area_t area = {left, top, left + w - 1, top + h - 1};
            lv_draw_rect(layer, &rect, &area);
        }

        // A stepped arch doubles as a smile when flipped vertically.
        void Arch(int step, int direction) const {
            Block(0, -direction * step, 3 * step, step);
            for (int side : {-1, 1}) {
                Block(side * 2 * step, 0, step + 2, step + 2);
                Block(side * 3 * step, direction * step, step, step);
            }
        }

        void Blush() const {
            const auto pink = lv_color_hex(0xff91b5);
            Block(0, 0, 24, 10, pink);
            Block(0, 0, 16, 18, pink);
            Block(-4, -3, 4, 4);
        }
    };

    void DrawMouth(const Pen& pen) const {
        int gap = speaking_ ? lip_gap_ : 0;
        if (!speaking_) {
            switch (eyes_) {
                case Eyes::Laughing:
                    gap = 9;
                    break;
                case Eyes::Crying:
                    gap = 6;
                    break;
                case Eyes::Wide:
                    gap = 12;
                    break;
                case Eyes::Sleep:
                    gap = 3;
                    break;
                default:
                    break;
            }
        }
        if (gap > 0) {
            // Upper and lower lips move apart on the same pixel grid as the eyes.
            int opening = 3 * ((gap + 2) / 3);
            int width = eyes_ == Eyes::Wide || eyes_ == Eyes::Sleep ? 6 : 12;
            pen.Block(0, -(opening + 3) / 2, width, 3);
            pen.Block(0, (opening + 3) / 2, width, 3);
            for (int side : {-1, 1}) {
                pen.Block(side * (width / 2 + 2), 0, 4, opening);
            }
        } else if (eyes_ == Eyes::Curious) {
            pen.Block(3, 0, 12, 4);
        } else if (eyes_ == Eyes::Sad || eyes_ == Eyes::Crying || eyes_ == Eyes::Angry) {
            pen.Arch(3, 1);
        } else {
            pen.Arch(3, -1);
        }
    }

    void DrawEye(const Pen& pen, int side) const {
        switch (eyes_) {
            case Eyes::Happy:
            case Eyes::Laughing:
                pen.Arch(5, 1);
                break;
            case Eyes::Curious:
                pen.Block(0, side < 0 ? 4 : -2, 14, side < 0 ? 18 : 32);
                break;
            case Eyes::Sad:
            case Eyes::Crying:
                pen.Arch(4, -1);
                if (eyes_ == Eyes::Crying)
                    pen.Block(0, 13, 4, 10);
                break;
            case Eyes::Angry:
                for (int i = -1; i <= 1; ++i)
                    pen.Block(i * 8, -side * i * 5, 8, 8);
                break;
            case Eyes::Sleep:
                pen.Block(0, 4, 24, 5);
                break;
            case Eyes::Wink:
                if (side > 0) {
                    pen.Arch(5, 1);
                    break;
                }
                [[fallthrough]];
            case Eyes::Open: {
                static constexpr int heights[] = {32, 16, 4, 16};
                pen.Block(0, 0, blink_frame_ == 2 ? 20 : 14, heights[blink_frame_]);
                break;
            }
            case Eyes::Wide:
                pen.Block(0, 0, 18, 36);
                break;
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
        // Keep all strokes inside the 63 px strip between status and subtitles.
        for (int side : {-1, 1}) {
            self->DrawEye({layer, x + side * 36, y - 10}, side);
            Pen{layer, x + side * 54, y + 18}.Blush();
        }
        self->DrawMouth({layer, x, y + 16});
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

    void SetPlaybackLevel(int level) { playback_level_.store(level, std::memory_order_relaxed); }

    ~RobotDisplay() override {
        DisplayLockGuard lock(this);
        if (blink_timer_)
            lv_timer_delete(blink_timer_);
        if (mouth_timer_)
            lv_timer_delete(mouth_timer_);
    }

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
        blink_timer_ = lv_timer_create(Blink, 3500, this);
        mouth_timer_ = lv_timer_create(UpdateLips, 100, this);
        lv_obj_set_style_text_align(chat_message_label_, LV_TEXT_ALIGN_LEFT, 0);
#if !CONFIG_USE_MULTILINE_CHAT_MESSAGE
        lv_obj_set_height(bottom_bar_, 36);
#endif
    }

    void PauseFace(bool paused) {
        DisplayLockGuard lock(this);
        for (auto timer : {blink_timer_, mouth_timer_}) {
            if (timer) {
                if (paused)
                    lv_timer_pause(timer);
                else
                    lv_timer_resume(timer);
            }
        }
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
        if (blink_frame_) {
            blink_frame_ = 0;
            lv_timer_set_period(blink_timer_, 3500);
            lv_timer_reset(blink_timer_);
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
