#include <driver/rtc_io.h>
#include <driver/spi_master.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_sleep.h>
#include <wifi_manager.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include "adc_battery_estimation.h"
#include "application.h"
#include "battery_trend.h"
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

// Manual power-off uses EXT0 so automatic idle sleep (EXT1) keeps its single-press wake.
class PowerButton : public Button {
    static constexpr uint16_t hold_ms = 5000;
    bool pending_ = false;

    static void PowerOff() {
        ESP_ERROR_CHECK(rtc_gpio_pullup_en(usr3));
        ESP_ERROR_CHECK(rtc_gpio_pulldown_dis(usr3));
        ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(usr3, 0));
        esp_deep_sleep_start();
    }

    // Check the RTC input before the button driver takes ownership of the pin.
    static gpio_num_t CheckWake() {
        if (esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_EXT0)) {
            const auto start = esp_timer_get_time();
            while (!rtc_gpio_get_level(usr3))
                vTaskDelay(1);
            if (esp_timer_get_time() - start < hold_ms * 1000LL)
                PowerOff();
            ESP_ERROR_CHECK(rtc_gpio_deinit(usr3));
        }
        return usr3;
    }

public:
    PowerButton() : Button(CheckWake(), false, hold_ms) {
        OnLongPress([this]() { pending_ = true; });
        // Wait for release so the same press cannot immediately wake the chip.
        OnPressUp([this]() {
            if (pending_) {
                pending_ = false;
                Application::GetInstance().Schedule(PowerOff);
            }
        });
    }
};

class Xiao114 : public WifiBoard {
    PowerButton up_;
    Button talk_{usr1}, down_{usr2};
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
        for (auto button : {&talk_, &down_, static_cast<Button*>(&up_)}) {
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
    struct Battery {
        std::mutex mutex;
        BatteryTrend trend;
        adc_oneshot_unit_handle_t unit = nullptr;
        adc_cali_handle_t cal = nullptr;

        Battery() {
            adc_oneshot_unit_init_cfg_t cfg{};
            cfg.unit_id = ADC_UNIT_1;
            if (adc_oneshot_new_unit(&cfg, &unit) != ESP_OK)
                return;
            adc_oneshot_chan_cfg_t channel{};
            channel.atten = ADC_ATTEN_DB_12;
            channel.bitwidth = ADC_BITWIDTH_DEFAULT;
            adc_cali_curve_fitting_config_t calibration{ADC_UNIT_1, ADC_CHANNEL_9, channel.atten,
                                                        channel.bitwidth};
            if (adc_oneshot_config_channel(unit, ADC_CHANNEL_9, &channel) != ESP_OK ||
                adc_cali_create_scheme_curve_fitting(&calibration, &cal) != ESP_OK) {
                adc_oneshot_del_unit(unit);
                unit = nullptr;
            }
        }

        bool Read(int& level, bool& charging, int& mv) {
            std::lock_guard lock(mutex);
            if (!unit)
                return false;
            auto now = esp_timer_get_time();
            if (trend.last < 0 || now - trend.last >= BatteryTrend::interval) {
                int samples[9];
                for (auto& value : samples) {
                    if (adc_oneshot_get_calibrated_result(unit, cal, ADC_CHANNEL_9, &value) !=
                        ESP_OK)
                        return false;
                }
                std::sort(samples, samples + 9);
                // D16, 316k/160k divider.
                int sample = (samples[4] * 476 + 80) / 160;
                if (sample < 2000 || sample > 4400)
                    return false;
                trend.Update(now, sample);
                if (!trend.count)
                    ESP_LOGI("XiaoBattery", "%d mV, rising=%d", trend.mv, trend.rising);
            }
            mv = trend.mv;
            charging = trend.rising;
            float volts = mv / 1000.0f;
            level = 0;
            for (int i = 1; i < DEFAULT_POINTS_COUNT; ++i) {
                auto high = default_battery_points[i - 1];
                auto low = default_battery_points[i];
                if (volts < low.voltage)
                    continue;
                float fraction =
                    std::min(1.f, (volts - low.voltage) / (high.voltage - low.voltage));
                level = low.capacity + fraction * (high.capacity - low.capacity) + 0.5f;
                break;
            }
            return true;
        }
    } battery_;

    bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        int mv;
        if (!battery_.Read(level, charging, mv))
            return false;
        discharging = !charging;
        return true;
    }

    void AddBatteryStatus(cJSON* root) override {
        auto battery = cJSON_AddObjectToObject(root, "battery");
        if (!battery)
            return;
        int level, mv;
        bool rising;
        if (!battery_.Read(level, rising, mv)) {
            cJSON_AddStringToObject(battery, "status", "無法讀取電量或確認充電狀態");
            return;
        }
        cJSON_AddNumberToObject(battery, "level", level);
        cJSON_AddNumberToObject(battery, "voltage_mv", mv);
        if (rising)
            cJSON_AddTrueToObject(battery, "charging");
        else
            cJSON_AddNullToObject(battery, "charging");
        cJSON_AddStringToObject(battery, "status",
                                rising
                                    ? "電壓持續上升，推測正在充電。電量為估計值。"
                                    : "無法確認是否正在充電，請查看紅色充電指示燈。電量為估計值。");
    }
};
}  // namespace xiao114
DECLARE_BOARD(xiao114::Xiao114);
