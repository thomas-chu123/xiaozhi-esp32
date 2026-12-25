#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <algorithm>
#include "adc_battery_monitor.h"
#include "application.h"
#include "button.h"
#include "codecs/no_audio_codec.h"
#include "config.h"
#include "grove_scanner.h"
#include "robot_display.h"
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
