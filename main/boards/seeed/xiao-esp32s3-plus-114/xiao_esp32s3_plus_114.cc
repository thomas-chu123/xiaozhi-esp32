#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_sleep.h>
#include <wifi_manager.h>
#include <algorithm>
#include <atomic>
#include "adc_battery_monitor.h"
#include "application.h"
#include "button.h"
#include "codecs/no_audio_codec.h"
#include "config.h"
#include "deep_sleep_power.h"
#include "grove_scanner.h"
#include "idle_policy.h"
#include "robot_display.h"
#include "settings.h"
#include "wifi_board.h"

namespace xiao114 {
#if CONFIG_USE_DEFAULT_MESSAGE_STYLE
class RobotCodec : public NoAudioCodecSimplexPdm {
    RobotDisplay& display_;

    int Write(const int16_t* data, int samples) override {
        int written = NoAudioCodecSimplexPdm::Write(data, samples);
        if (written > 0) {
            // Sample the PCM after the blocking I2S write. Never call LVGL on the audio task.
            uint32_t sum = 0;
            for (int i = 0; i < written; i += 4) {
                sum += std::abs(static_cast<int>(data[i]));
            }
            display_.SetPlaybackLevel(output_volume() ? sum / ((written + 3) / 4) : 0);
        }
        return written;
    }

public:
    explicit RobotCodec(RobotDisplay& display)
        : NoAudioCodecSimplexPdm(16000, 24000, amp_bclk, amp_ws, amp_data, mic_clk, mic_data),
          display_(display) {}
};
#endif

class Xiao114 : public WifiBoard {
    Button talk_{usr1}, down_{usr2}, up_{usr3};
    RobotDisplay* display_ = nullptr;

    IdlePolicy idle_;
    Stage stage_ = Stage::Active;
    esp_timer_handle_t tick_ = nullptr;
    std::atomic<bool> pressed_{false};
    bool sleeping_ = false;

    static bool ButtonHeld() {
        return !gpio_get_level(usr1) || !gpio_get_level(usr2) || !gpio_get_level(usr3);
    }

    void ShowStage(Stage next) {
        if (stage_ == next)
            return;
        stage_ = next;
#if CONFIG_USE_DEFAULT_MESSAGE_STYLE
        display_->PauseFace(next == Stage::Dark);
#endif
        if (next == Stage::Active) {
            GetBacklight()->RestoreBrightness();
            if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle)
                display_->SetEmotion("neutral");
        } else if (next == Stage::Dim) {
            GetBacklight()->SetBrightness(std::min<int>(20, GetBacklight()->brightness()));
            display_->SetEmotion("sleepy");
        } else {
            GetBacklight()->SetBrightness(0);
        }
    }

    void ResetIdle() {
        idle_.since = -1;
        ShowStage(Stage::Active);
    }

    // Run Wi-Fi teardown and manual sleep outside the application and timer tasks.
    void Sleep() {
        auto& wifi = WifiManager::GetInstance();
        wifi.StopStation();
        auto idle = []() {
            return Application::GetInstance().GetDeviceState() == kDeviceStateIdle &&
                   Application::GetInstance().GetAudioService().IsIdle();
        };
        bool armed = true;
        for (auto pin : {usr1, usr2, usr3})
            armed &= gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL) == ESP_OK;
        armed &= esp_sleep_enable_gpio_wakeup() == ESP_OK;
        bool deep = IsDeepSleepPowerOffEnabled();
        auto remaining = idle_.Remaining(esp_timer_get_time());
        if (deep)
            armed &= remaining > 0 && esp_sleep_enable_timer_wakeup(remaining) == ESP_OK;
        bool timed_out = false;
        if (armed && !pressed_.load() && !ButtonHeld() && idle() &&
            esp_light_sleep_start() == ESP_OK) {
            // A simultaneous GPIO wake takes precedence over the timer.
            auto causes = esp_sleep_get_wakeup_causes();
            timed_out = deep && (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) &&
                        !(causes & (1UL << ESP_SLEEP_WAKEUP_GPIO));
        }
        if (deep)
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
        for (auto pin : {usr1, usr2, usr3})
            gpio_wakeup_disable(pin);
        if (IdlePolicy::EnterDeep(timed_out, pressed_.load() || ButtonHeld(), idle()))
            TryPowerOffDeepSleep(usr3);

        Application::GetInstance().Schedule([this]() {
            sleeping_ = false;
            ResetIdle();
            ESP_ERROR_CHECK(esp_timer_start_once(tick_, IdlePolicy::second));
        });
        wifi.StartStation();
    }

    void CheckIdle() {
        bool idle = !pressed_.exchange(false) && !ButtonHeld() &&
                    Application::GetInstance().CanEnterSleepMode();
        auto now = esp_timer_get_time();
        auto next = idle_.Update(now, idle);
        if (next == Stage::Light) {
            ShowStage(Stage::Dark);
            sleeping_ = true;
            if (xTaskCreate(
                    [](void* arg) {
                        auto self = static_cast<Xiao114*>(arg);
                        self->Sleep();
                        vTaskDelete(nullptr);
                    },
                    "xiao_sleep", 6144, this, 4, nullptr) == pdPASS)
                return;
            sleeping_ = false;
            ResetIdle();
        } else {
            ShowStage(next);
        }
        ESP_ERROR_CHECK(esp_timer_start_once(tick_, IdlePolicy::second));
    }

    void InitIdle() {
        Settings settings("wifi", false);
        if (!settings.GetBool("sleep_mode", true))
            return;
        for (auto button : {&talk_, &down_, &up_}) {
            button->OnPressDown([this]() {
                pressed_ = true;
                Application::GetInstance().Schedule([this]() {
                    if (!sleeping_)
                        ResetIdle();
                });
            });
        }
        esp_timer_create_args_t args = {};
        args.callback = [](void* arg) {
            auto self = static_cast<Xiao114*>(arg);
            Application::GetInstance().Schedule([self]() { self->CheckIdle(); });
        };
        args.arg = this;
        args.name = "xiao_idle";
        ESP_ERROR_CHECK(esp_timer_create(&args, &tick_));
        ESP_ERROR_CHECK(esp_timer_start_once(tick_, IdlePolicy::second));
    }

    void InitDisplay() {
        spi_bus_config_t bus = {};
        bus.mosi_io_num = mosi;
        bus.miso_io_num = -1;
        bus.sclk_io_num = clk;
        bus.quadwp_io_num = bus.quadhd_io_num = -1;
        bus.max_transfer_sz = width * height * 2;
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
        esp_lcd_panel_io_spi_config_t io_cfg = {};
        io_cfg.cs_gpio_num = cs;
        io_cfg.dc_gpio_num = dc;
        io_cfg.pclk_hz = 40000000;
        io_cfg.trans_queue_depth = 10;
        io_cfg.lcd_cmd_bits = io_cfg.lcd_param_bits = 8;
        esp_lcd_panel_io_handle_t io = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_cfg, &io));
        esp_lcd_panel_dev_config_t cfg = {};
        cfg.reset_gpio_num = rst;
        cfg.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
        cfg.bits_per_pixel = 16;
        esp_lcd_panel_handle_t panel = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &cfg, &panel));
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));
        ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel, true));
        ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel, true, false));
        display_ =
            new RobotDisplay(io, panel, width, height, offset_x, offset_y, true, false, true);
    }

    void Volume(int delta) {
        Application::GetInstance().Schedule([this, delta]() {
            auto* codec = GetAudioCodec();
            codec->SetOutputVolume(std::clamp(codec->output_volume() + delta, 0, 100));
        });
    }

public:
    Xiao114() {
        InitDisplay();
        InitGroveScanner();
        GetBacklight()->RestoreBrightness();
        talk_.OnClick([]() { Application::GetInstance().ToggleChatState(); });
        talk_.OnLongPress(
            [this]() { Application::GetInstance().Schedule([this]() { EnterWifiConfigMode(); }); });
        down_.OnClick([this]() { Volume(-5); });
        up_.OnClick([this]() { Volume(5); });
        InitIdle();
    }

    AudioCodec* GetAudioCodec() override {
#if CONFIG_USE_DEFAULT_MESSAGE_STYLE
        static RobotCodec codec(*display_);
#else
        static NoAudioCodecSimplexPdm codec(16000, 24000, amp_bclk, amp_ws, amp_data, mic_clk,
                                            mic_data);
#endif
        return &codec;
    }
    Display* GetDisplay() override { return display_; }
    Backlight* GetBacklight() override {
        static PwmBacklight light(bl, false);
        return &light;
    }
    bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        // D16 = GPIO10 = ADC1_CH9. No dedicated charge-status line.
        static AdcBatteryMonitor battery(ADC_UNIT_1, ADC_CHANNEL_9, 316.0f, 160.0f);
        level = battery.GetBatteryLevel();
        charging = battery.IsCharging();
        discharging = battery.IsDischarging();
        return true;
    }
};
}  // namespace xiao114
DECLARE_BOARD(xiao114::Xiao114);
