#include "grove_scanner.h"

#include <driver/i2c_master.h>
#include <esp_log.h>
#include <atomic>
#include <cstdio>
#include "application.h"
#include "config.h"
#include "mcp_server.h"

namespace xiao114 {
namespace {
constexpr char tag[] = "GroveI2C";
i2c_master_bus_handle_t bus = nullptr;
// Only startup and the application task access the cached result and busy flag.
std::string last_scan;
bool scanning = false;
constexpr uint8_t seeeduino_address = 0x08;
TaskHandle_t worker = nullptr;
i2c_master_dev_handle_t seeeduino = nullptr;
// Publish D2 and A0 together, with -1 reserved for unavailable data.
std::atomic<int> sample{-1};

constexpr uint32_t scan_request = 1;
constexpr uint32_t led_request = 2;
std::atomic<int> pending_led{-1};

ToolResult SetLed(const PropertyList& properties) {
    if (sample.load() < 0) {
        return std::unexpected("Seeeduino 尚未連線，未送出 LED 指令。");
    }
    const bool on = properties["on"].value<bool>();
    int empty = -1;
    if (!pending_led.compare_exchange_strong(empty, on ? 1 : 0)) {
        return std::unexpected("上一筆 LED 指令仍在處理，請稍後再試。");
    }
    xTaskNotify(worker, led_request, eSetBits);
    return std::string(on ? "已排程開燈，請查詢 D2 確認。" : "已排程關燈，請查詢 D2 確認。");
}

// Temperature and humidity in tenths. Never publish a partial DHT11 frame.
std::atomic<int> climate{-1};

int DecodeDht11(const uint8_t* frame) {
    const auto checksum = static_cast<uint8_t>(frame[1] + frame[2] + frame[3] + frame[4]);
    if (frame[0] != 0xD3 || checksum != frame[5] || frame[2] > 9 || frame[4] > 9) {
        return -1;
    }
    const int humidity = frame[1] * 10 + frame[2];
    const int temperature = frame[3] * 10 + frame[4];
    if (humidity > 1000 || temperature > 500) {
        return -1;
    }
    return (temperature << 16) | humidity;
}

ToolResult QueryClimate(const PropertyList&) {
    const int value = climate.load();
    if (value < 0) {
        return std::unexpected("D3 尚無有效溫溼度，請等待 3 秒後重試或檢查 DHT11 接線。");
    }
    const int t = value >> 16;
    const int h = value & 0xffff;
    char result[80];
    std::snprintf(result, sizeof(result), "室溫 %d.%d °C，相對溼度 %d.%d%%", t / 10, t % 10, h / 10,
                  h % 10);
    return std::string(result);
}

void ReadSeeeduino() {
    uint8_t data[9] = {};
    auto err = i2c_master_probe(bus, seeeduino_address, 30);
    if (err == ESP_OK) {
        err = i2c_master_receive(seeeduino, data, sizeof(data), 30);
    }
    const int a0 = (data[1] << 8) | data[2];
    static bool failed = false;
    if (err != ESP_OK || data[0] > 1 || a0 > 1023) {
        climate.store(-1);
        sample.store(-1);
        if (!failed) {
            ESP_LOGW(tag, "Seeeduino 0x08: %s",
                     err == ESP_OK ? "invalid D2/A0" : esp_err_to_name(err));
        }
        failed = true;
        return;
    }
    failed = false;
    sample.store((data[0] << 16) | a0);
    const int value = DecodeDht11(data + 3);
    climate.store(value);
    if (value < 0) {
        ESP_LOGI(tag, "Seeeduino 0x08 D2=%d A0=%d DHT11 unavailable", data[0], a0);
    } else {
        const int t = value >> 16;
        const int h = value & 0xffff;
        ESP_LOGI(tag, "Seeeduino 0x08 D2=%d A0=%d DHT11=%d.%d C %d.%d%% RH", data[0], a0, t / 10,
                 t % 10, h / 10, h % 10);
    }
}

ToolResult QuerySeeeduino(const PropertyList&) {
    if (pending_led.load() >= 0) {
        return std::string("LED 指令處理中，請稍後再查詢。");
    }
    const int value = sample.load();
    if (value < 0) {
        return std::unexpected("尚未收到 Seeeduino 0x08 的有效資料，請檢查接線及從機程式。");
    }
    return std::string("D2=") + std::to_string(value >> 16) +
           " A0=" + std::to_string(value & 0xffff);
}

std::string Scan() {
    std::string addresses;
    bool imu_address = false;
    // Skip reserved 7-bit addresses. Probe only, without reading or writing registers.
    for (int addr = 0x08; addr <= 0x77; ++addr) {
        const auto err = i2c_master_probe(bus, addr, 30);
        if (err == ESP_ERR_NOT_FOUND) {
            continue;
        }
        if (err != ESP_OK) {
            ESP_LOGW(tag, "Probe 0x%02X failed: %s", addr, esp_err_to_name(err));
            return std::string("I2C 掃描中斷，請檢查接線與上拉電阻。") + esp_err_to_name(err);
        }
        char hex[5];
        std::snprintf(hex, sizeof(hex), "0x%02X", addr);
        if (!addresses.empty()) {
            addresses += ", ";
        }
        addresses += hex;
        imu_address |= addr == 0x6A;
    }
    ESP_LOGI(tag, "SDA=%d SCL=%d ACK: %s", grove_sda, grove_scl,
             addresses.empty() ? "none" : addresses.c_str());
    if (addresses.empty()) {
        return "I2C 沒有位址回應，板載 IMU 的 0x6A 也沒有回應。";
    }
    return "I2C 回應位址：" + addresses +
           (imu_address ? "。0x6A 通常是板載 IMU。" : "。板載 IMU 的 0x6A 沒有回應。") +
           "位址無法確認型號、Hub 插座或感測值。";
}

void GroveWorker(void*) {
    if (seeeduino) {
        ReadSeeeduino();
    }
    for (;;) {
        uint32_t requests = 0;
        xTaskNotifyWait(0, UINT32_MAX, &requests, seeeduino ? pdMS_TO_TICKS(1000) : portMAX_DELAY);
        if (requests & led_request) {
            const int level = pending_led.load();
            const uint8_t command[] = {0x02, static_cast<uint8_t>(level)};
            const auto err = i2c_master_transmit(seeeduino, command, sizeof(command), 30);
            ReadSeeeduino();
            const int value = sample.load();
            if (err != ESP_OK) {
                ESP_LOGW(tag, "D2 write failed: %s", esp_err_to_name(err));
            } else if (value < 0 || (value >> 16) != level) {
                ESP_LOGW(tag, "D2=%d not confirmed", level);
            }
            pending_led.store(-1);
        } else if (seeeduino) {
            ReadSeeeduino();
        }
        if (requests & scan_request) {
            Application::GetInstance().Schedule([result = Scan()]() mutable {
                last_scan = std::move(result);
                scanning = false;
            });
        }
    }
}

ToolResult Query(const PropertyList& properties) {
    if (!bus) {
        return std::unexpected("Grove I2C 初始化失敗，請檢查接線並重新開機。");
    }
    if (scanning) {
        return std::string("掃描中，請稍後用 refresh=false 查詢。");
    }
    if (properties["refresh"].value<bool>()) {
        if (!worker) {
            return std::unexpected("記憶體不足，無法啟動 I2C 掃描。");
        }
        scanning = true;
        xTaskNotify(worker, scan_request, eSetBits);
        return std::string("已啟動掃描，請用 refresh=false 再次查詢結果。");
    }
    return last_scan;
}
}  // namespace

void InitGroveScanner() {
    i2c_master_bus_config_t cfg = {};
    cfg.i2c_port = I2C_NUM_0;
    cfg.sda_io_num = grove_sda;
    cfg.scl_io_num = grove_scl;
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt = 7;
    cfg.flags.enable_internal_pullup = true;
    const auto err = i2c_new_master_bus(&cfg, &bus);
    if (err == ESP_OK) {
        last_scan = Scan();
        i2c_device_config_t device = {};
        device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        device.device_address = seeeduino_address;
        device.scl_speed_hz = 100000;
        const auto status = i2c_master_bus_add_device(bus, &device, &seeeduino);
        if (status != ESP_OK) {
            seeeduino = nullptr;
            ESP_LOGW(tag, "Seeeduino init failed: %s", esp_err_to_name(status));
        }
        if (xTaskCreate(GroveWorker, "grove", 4096, nullptr, 2, &worker) != pdPASS) {
            worker = nullptr;
            ESP_LOGW(tag, "Grove worker unavailable");
        } else if (seeeduino) {
            McpServer::GetInstance().AddTool(
                "self.grove.read_seeeduino",
                "查詢 Seeeduino 最近一次 D2 數位電位（0 或 1）及 A0 原始類比值（0 到 1023）。",
                PropertyList(), QuerySeeeduino);
            McpServer::GetInstance().AddTool(
                "self.grove.read_dht11",
                "查詢室內目前溫度與相對溼度，由 Seeeduino D3 的 DHT11 實測。", PropertyList(),
                QueryClimate);
            McpServer::GetInstance().AddTool(
                "self.grove.set_led",
                "控制 Seeeduino D2 的 LED，on=true 開燈，false 關燈。排程後用 "
                "self.grove.read_seeeduino 查詢 D2，1 為開，0 為關。",
                PropertyList({Property("on", kPropertyTypeBoolean)}), SetLed);
        }
    } else {
        bus = nullptr;
        ESP_LOGW(tag, "Bus init failed: %s", esp_err_to_name(err));
    }
    McpServer::GetInstance().AddTool(
        "self.grove.scan",
        "查詢開機或最近一次 Grove I2C 掃描結果。僅要求重新掃描時設 refresh=true，"
        "然後用 refresh=false 取得結果。不可依位址猜測感測值或型號。",
        PropertyList({Property("refresh", kPropertyTypeBoolean, false)}), Query);
}
}  // namespace xiao114
