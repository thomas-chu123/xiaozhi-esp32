# Seeed XIAO ESP32-S3 Plus 1.14 IPS Display

適用 Seeed Display Gadgets 1.14 吋 ESP32-S3 Plus。依專案預設使用 16 MB Flash、v2/16m.csv 分割表與 Octal PSRAM。請先確認實機容量並備份原廠韌體。此板型未經實機驗證。

## 建置

預設訊息樣式使用黑底、白色雙眼與白字。底部字幕採用 20 像素字型，靠左對齊。開機和更新資源時會固定使用深色主題。以下指令使用繁體中文介面及「你好小智」喚醒詞。更新喚醒詞時，請同步燒錄應用程式和包含 WakeNet 模型的資源分割區。

在專案根目錄使用已啟動 ESP-IDF 6.1 的終端機。下列建置會重新產生專案設定，不會寫入裝置。

```sh
python3 scripts/build.py seeed/xiao-esp32s3-plus-114 --name xiao-esp32s3-plus-114 --language zh-TW --wake-word nihaoxiaozhi --wake-word-display-name 你好小智
```

VS Code 的 Target 選 esp32s3，Target Board 選 Seeed XIAO ESP32-S3 Plus 1.14 IPS Display。主控台必須選 USB Serial/JTAG，GPIO43、44 用作按鍵。請勿套用其他板型的 OTA 映像。

## 腳位與驗收

| 功能 | ESP32-S3 GPIO | 實機檢查 |
| --- | --- | --- |
| ST7789 | CS 3、DC 4、CLK 7、MOSI 9、RST 13、BL 12 | 橫向 240×135，確認方向、色彩和邊界。偏移先用 40、53 |
| PDM | CLK 1、DATA 2 | 配網後說「你好小智」，確認收音和喚醒 |
| 外接 MAX98357A | DIN 38、BCLK 39、LRC 40 | 共地，搭配喇叭測試回音，先用低音量 |
| USR1 | 43 | 短按切換對話，長按進入配網 |
| USR2、USR3 | 44、11 | 音量減、加，每次 5 |
| 電池 | 10，ADC1 CH9 | 316k/160k 分壓，充放電依軟體估計，USB 單獨供電時電量無參考價值 |
| Grove | SDA 5、SCL 6 | 開機掃描 I2C，與板載 IMU 共用 |

參考 [Seeed 範例](https://github.com/Seeed-Projects/Display-Gadgets/tree/main/code_GFX2/Function/114_ESP32) 與 [Arduino 腳位](https://github.com/espressif/arduino-esp32/tree/master/variants/XIAO_ESP32S3_Plus)。

## Grove I2C 掃描

更換模組前先拔掉 USB 並斷開電池。只接線序相符、支援 3.3 V 且位址不衝突的 I2C 模組。Temperature V1.0 類比輸出與 Variable Color LED 的 PWM 輸入不能接在此 Hub 上共用訊號線。

1. 先不接外部模組開機，在 ESP-IDF Monitor 搜尋 `GroveI2C`。正常情況下可見板載 IMU 的 `0x6A`。
2. 斷電後只加一個模組，再開機比對新增的位址。例如接上 SHT31 後，預期看到 `SDA=5 SCL=6 ACK: 0x44, 0x6A`。
3. 連線後問「小智，Grove 有哪些 I2C 位址？」或「小智，重新掃描 Grove」。確認重掃時仍能對話。若掃描中斷，先斷電檢查接線與上拉電阻。

MCP 工具 `self.grove.scan` 用 `{}` 讀取最近一次結果，用 `{"refresh":true}` 啟動背景重掃，再用 `{}` 查詢。掃描範圍為 7 位元位址 `0x08` 到 `0x77`。只探測 ACK，無法判定 Hub 插座、同位址裝置數量、型號或感測值。
