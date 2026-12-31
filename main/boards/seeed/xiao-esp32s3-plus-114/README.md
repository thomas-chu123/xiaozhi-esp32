# Seeed XIAO ESP32-S3 Plus 1.14 IPS Display

適用 Seeed Display Gadgets 1.14 吋 ESP32-S3 Plus。依專案預設使用 16 MB Flash、v2/16m.csv 分割表與 Octal PSRAM。請先確認實機容量並備份原廠韌體。此板型未經實機驗證。

## 建置

預設訊息樣式使用黑底、白色雙眼與白字。底部字幕採用 20 像素字型，靠左對齊。開機和更新資源時會固定使用深色主題。以下指令使用繁體中文介面及「Hey, Kira」喚醒詞。更新喚醒詞時，請同步燒錄應用程式和包含 WakeNet9 模型 `wn9_heykira_tts3` 的資源分割區。

在專案根目錄使用已啟動 ESP-IDF 6.1 的終端機。下列建置會重新產生專案設定，不會寫入裝置。

```sh
python3 scripts/build.py seeed/xiao-esp32s3-plus-114 --name xiao-esp32s3-plus-114 --language zh-TW
```

使用 `zh-TW` 時，開機 Console 會顯示 `Traditional Chinese conversion enabled`。AI 回覆、語音辨識、通知字幕與雲端警示在顯示前會套用單字及雙字詞轉換。自訂 JSON 僅轉換顯示用的副本。語音仍由伺服器產生。

此板型的預設資源會把 `main/zh_tw/supplement_20_4.dat` 合併到 20 px 字型，包含「颱」等繁體字。一般建置不需要下載字型。更換 xiaozhi-fonts 時，須核對 CBIN 排列、字距與字元順序，並執行 `python3 -m unittest scripts.tests.test_zh_tw_font`。若需更新補充字形，安裝 Pillow 和 fontTools 後，以 `python3 scripts/generate_zh_tw_font.py <字型路徑>` 讀取 [Noto Sans TC](https://github.com/google/fonts/tree/main/ofl/notosanstc) 的可變字型。授權見 `main/zh_tw/OFL.txt`。

VS Code 的 Target 選 esp32s3，Target Board 選 Seeed XIAO ESP32-S3 Plus 1.14 IPS Display。主控台必須選 USB Serial/JTAG，GPIO43、44 用作按鍵。請勿套用其他板型的 OTA 映像。

## Flash 備份、檢查與燒錄

從專案根目錄執行，先將 `XIAO_PORT` 和 `ARDUINO_PORT` 設成各板的實際序列埠。XIAO 使用 ESP-IDF 6.1 的 esptool 5，Seeeduino V4.x 使用 avrdude 和 Uno bootloader（115200 baud）。`sketch` 另需 arduino-cli 及 arduino:avr 核心。

```sh
./scripts/xiao_backup_flash.sh "$XIAO_PORT"
./scripts/arduino_backup_flash.sh "$ARDUINO_PORT"
./scripts/xiao_check_flash.sh "$XIAO_PORT" build
./scripts/arduino_check_flash.sh "$ARDUINO_PORT" sketch
```

備份預設存放在 `backups/`，附 SHA-256。XIAO 完整映像可能含 Wi-Fi 憑證，請妥善保管。檢查時省略第二個參數只查裝置資訊，指定映像才會比對內容。讀取也可能造成重啟。

下列指令會要求輸入 `xiao` 或 `arduino` 才寫入。`build` 使用目前的 `build/flash_args`，包含初始 OTA 資料和資源。`sketch` 重新編譯本板的 `seeeduino_slave`，也可以改用不含 bootloader 的應用程式 `.hex`。


版本號沿用根目錄 `CMakeLists.txt` 的 `PROJECT_VER`。發行新版前手動更新並重新建置。關閉序列埠監控後執行燒錄指令，腳本會重啟裝置，依 OTA 開機設定讀取板上版本，並在確認前顯示待燒錄映像檔的版本。更新後可說「Hey, Kira」，再問「目前韌體版本」，透過 `self.get_firmware_version` 查詢執行中的版本。

```sh
./scripts/xiao_burn_flash.sh "$XIAO_PORT" build
./scripts/arduino_burn_flash.sh "$ARDUINO_PORT" sketch
```

檢查或還原備份時，將第二個參數換成對應板子的 `.bin` 路徑。若有同名 `.bin.sha256` 會先驗證。XIAO 還原會覆寫全部 16 MiB，包含 NVS。Arduino 備份讀取 32 KiB Flash，不含 EEPROM，透過 Uno 序列埠比對及還原時只處理前 32256 位元組，保留 bootloader。

## 腳位與驗收

| 功能 | ESP32-S3 GPIO | 實機檢查 |
| --- | --- | --- |
| ST7789 | CS 3、DC 4、CLK 7、MOSI 9、RST 13、BL 12 | 橫向 240×135，確認方向、色彩和邊界。偏移先用 40、53 |
| PDM | CLK 1、DATA 2 | 配網後說「Hey, Kira」，確認收音和喚醒 |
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

## Seeeduino 與 Grove Base Shield

XIAO 是唯一的 I2C 主機。此板型預設每秒讀取一次 7 位元位址 `0x08`，請保留給 Seeeduino。Base Shield 提供接頭，Seeeduino 控制 D2 LED，並讀取 A0 和 D3 的 DHT11。

1. 將 [從機範例](seeeduino_slave/seeeduino_slave.ino) 用 Arduino IDE 上傳到 Seeeduino V4.x（ATmega328P、Uno 相容）。如果已有從機程式，確認它能在收到讀取要求時回傳十四個位元組，前三個依序為 D2（0 或 1）、A0 高位元組、A0 低位元組。A0 採 10 位元原始值。其他型號需確認 I2C 腳位、電壓與 ADC 解析度。
2. 兩板斷電後，將高電位點亮的 Grove LED 模組接 Shield 的 D2，類比模組接 A0。若使用一般紅色裸 LED，將 D2 經 330 Ω 電阻接 LED 正極，負極接 GND。D2 是輸出，請先移除原按鈕或其他輸出訊號。開機預設熄滅。
3. 將 [Seeeduino V4.2](https://wiki.seeedstudio.com/Seeeduino_v4.2/) 和 [Base Shield V2](https://wiki.seeedstudio.com/Base_Shield_V2/) 的電壓開關都設為 3.3 V，確認 SDA、SCL 上拉到 3.3 V。若從機使用 5 V 邏輯，需加雙向 I2C 電平轉換器。
4. 兩板各自用 USB 供電時，使用隔離 VCC 的三線接法。XIAO Grove 的 GPIO5 接 Shield I2C 埠的 SDA，GPIO6 接 SCL，GND 接 GND。不要用完整四芯線將兩板電源互接。接線前按板上標示確認線序。
5. 上電後在 XIAO 的 ESP-IDF Monitor 搜尋 `GroveI2C`。開機掃描預期有 `0x08` 和 IMU 的 `0x6A`。確認開機時 D2=0。若只有 0x6A，先檢查從機位址與接線。
6. 連線後問「小智，Seeeduino 的 D2 和 A0 現在是多少？」。MCP 工具 `self.grove.read_seeeduino` 使用空參數 `{}` 取得最近一次讀值。讀取失敗或數值超出範圍時清除舊值，只在第一次失敗時記錄警告，之後自動重試。可用 `self.grove.scan` 重新確認位址。

### 透過 XIAO 控制 D2

兩端都要更新韌體。對小智說「打開 Seeeduino 的 LED」或「關掉 Seeeduino 的 LED」。工具 `self.grove.set_led` 接受 `{"on":true}` 或 `{"on":false}`。XIAO 會向 0x08 寫入兩個位元組，開燈為 `02 01`，關燈為 `02 00`。從機只接受這兩種指令，原本只支援讀取的從機需加入 `Wire.onReceive`。

工具回覆表示指令已排程。待寫入完成後用 `self.grove.read_seeeduino` 查詢 D2，確認開燈為 1、關燈為 0，並檢查實際亮滅及 A0 讀值。若 D2=1 但燈未亮，請檢查 LED 極性、接線和模組的觸發電位。

### D3 溫溼度感測器

斷電後將 [Grove DHT11](https://wiki.seeedstudio.com/Grove-TemperatureAndHumidity_Sensor/) 插到 Seeeduino Base Shield 的 D3。感測器由 Seeeduino 讀取，無須額外安裝 Arduino 函式庫。Grove I2C 掃描仍只會看到 Seeeduino 的 `0x08` 和原有裝置。

Seeeduino 每 2.5 秒取樣一次。I2C 回應的第 4 個位元組為有效標記 `0xD3`（無效時為 0），第 5 到 9 個為 DHT11 的溼度整數、溼度小數、溫度整數、溫度小數和校驗和。XIAO 每秒讀取一次，支援 0–50 °C。若逾時、校驗失敗或超出範圍，溫溼度會標為無效，D2 與 A0 仍可獨立使用。

兩端更新後等待約 3 秒，查看 `GroveI2C` 的 `DHT11` 紀錄。問「小智，現在室內溫度和溼度是多少？」會使用 `self.grove.read_dht11`（參數 `{}`）。若持續出現 `DHT11 unavailable`，請斷電檢查模組型號、D3 接頭和供電。

Seeeduino 的序列監控視窗使用 115200 baud。若看到 `D3 stuck low`，表示發送起始訊號前 D3 已為低電位。可斷電拔除 D2、D3 模組，再通電檢查。空接 D3 時預期顯示 `no response on D3`。若空接正常，斷電後只接 D3 測試，再逐一接回其他模組。正常回傳時 `DHT11 bytes` 會列出原始五個位元組。

### A2 紅外線溫度感測器 V1.0

將 [Grove Infrared Temperature Sensor](https://wiki.seeedstudio.com/Grove-Infrared_Temperature_Sensor/) 插到 Base Shield A2，保留 A3 給同一模組。第 10 個位元組為 0xA2，接著是 A2（周圍溫度）與 A3（紅外線訊號）各 16 次 ADC 取樣總和，各兩個位元組，高位在前。使用 3.3 V AVcc，未切換 A0 參考電壓。

問「小智，紅外線測到的物體表面溫度是多少？」或以空參數呼叫 `self.grove.read_infrared`。依 [Seeed 範例](https://files.seeedstudio.com/wiki/Grove-Infrared_Temperature_Sensor/res/MeasureTemperature.zip) 的熱敏電阻表插值，並對放大後的熱電堆電壓表做三次多項式擬合，再以二分法求物溫。周圍溫度限制 0–60 °C，物溫限制 −10–100 °C。類比輸入無法可靠判斷模組是否插入。

預設零點 500 mV，讀值僅供估算。校正前讓模組與室溫物體同溫至少 5 分鐘，依實測 AVcc 調整換算，將 A3sum 多次平均乘以 AVcc 毫伏數再除以 16368，更新 `zero_mv`。以約 9 公分為起點，比對已知表面溫度與距離。無須連接 D3 即可使用。

## USR3 手動開關機

開機時短按 USR3 增加音量，長按至少 5 秒再放開可進入深眠。這是軟體關機，外接模組仍可能耗電。手動關機不受自動待機設定影響。

手動關機後，再次按住 USR3，晶片喚醒後會計時 5 秒。按滿後放開才會啟動螢幕及語音服務。提早放開會回到深眠。實測時可按住約 6 秒，預留晶片喚醒時間。重新接電或重置仍會直接開機。

## Kira 待機省電

裝置處於閒置狀態、語音通道關閉且音訊佇列清空後，每秒檢查一次。按鍵或偵測到活動會重新計時，並恢復儲存的亮度。

| 累計閒置時間 | 動作 | 喚醒方式 |
| --- | --- | --- |
| 30 秒 | 背光降至最高 20%，預設表情改為睡眼 | 喚醒詞或任一按鍵 |
| 60 秒 | 關閉背光並暫停預設臉部動畫 | 喚醒詞或任一按鍵 |
| 30 分鐘 | 暫停 Wi-Fi，進入淺眠 | 任一按鍵，醒來後重新連線 |
| 8 小時 | 由淺眠計時器喚醒後轉入深眠 | 短按 USR3（GPIO 11）重新開機 |

以上時間從同一次閒置開始累計，淺眠約持續 7 小時 30 分鐘。開機時若 Wi-Fi 設定的 sleep_mode 關閉，停用全部階段。若只關閉 deep_sleep，淺眠會持續到按鍵喚醒。實機驗證時應分別測試熄屏後語音喚醒、三鍵淺眠喚醒、Wi-Fi 重連後對話及 USR3 深眠喚醒。

### 從 Console 判讀待機狀態

篩選 `XiaoSleep`。一般應用程式日誌的括號顯示系統時間 `YYYY-MM-DD HH:MM:SS`，例如 `I (2026-12-31 14:05:09) XiaoSleep: Entering light sleep idle=1800 s`。冷開機尚未校時時，若系統年份早於 2020，會顯示 `unsynced 00:00:05` 之類的時間。收到伺服器時間並看到 `Applied timezone via TZ=UTC-08:00` 後，後續時間為台灣時間（UTC+8）。開機初期和部分 Wi-Fi、藍牙訊息仍可能顯示毫秒數。

校時可能讓時鐘跳動，跨午夜也會回到零點。用 `idle` 看連續閒置秒數，用 `Light sleep returned` 的毫秒數看實際淺眠時長。

- `mode=awake display=dim/off/restore` 分別表示降亮度、熄屏、恢復亮度，CPU 仍醒著。
- `Preparing light sleep, deep=1 remaining=26999 s` 表示距離自動深眠約剩 7.5 小時。若為 `deep=0`，未啟用深眠計時器，可忽略剩餘秒數。
- `Entering light sleep` 表示即將呼叫淺眠。睡眠中不會定期輸出。若看到 `Sleep cancelled` 或回傳錯誤，這次未正常進入淺眠。
- `Light sleep returned ESP_OK` 後，`GPIO=1` 表示按鍵喚醒，優先於計時器。`timer=1 GPIO=0` 表示計時到期，仍閒置且無按鍵時才會看到 `Entering automatic deep sleep`。若接著出現 `Deep sleep skipped`，裝置會恢復運作。
- `Entering manual deep sleep` 是手動關機。下次開機的 `Deep sleep -> awake` 可確認上次確實進入深眠。USB Serial/JTAG 可能在休眠時中斷，重新連線可能錯過開機訊息。


## 電池狀態

D16 只能量測分壓。每隔至少 5 秒取 9 次讀值的中位數，平滑後依電壓曲線估算百分比。約 6 分鐘後，若前後兩段平均電壓都上升，且首尾相差至少 5 mV，才推測正在充電。每 12 筆記錄一次 XiaoBattery 電壓。

此板的 self.get_device_status 回傳 battery.level、voltage_mv、charging 和 status。charging 為 true 表示推測充電，null 表示無法確認。讀取失敗只回傳 status。接近滿電、負載改變或只有 USB 供電時，請以充電指示燈及實測為準。

## macOS 睡眠診斷

在專案根目錄執行。使用已安裝 pyserial 的 ESP-IDF Python，以下為本機 ESP-IDF 6.1.1 路徑。若已用 screen 監控同一序列埠，先在該視窗按 Ctrl+A，再按 K 和 Y 結束。只做 detach 仍會佔用序列埠。

```sh
~/.espressif/tools/python/v6.1.1/venv/bin/python3 scripts/xiao_monitor.py | tee -a "$HOME/xiao-$(date +%Y%m%d-%H%M%S).log"
```

監控程式自動尋找 Espressif USB Serial/JTAG（303A:1001），斷線後每秒重試。若有多個符合的裝置，在腳本名稱後加上指定的 /dev/cu.usbmodem… 路徑。按 Ctrl+C 結束。日誌可能含 SSID 或對話內容，分享前請遮蔽。

- 搜尋 XiaoSleep。核對 Stopping Wi-Fi、StopStation returned、三個 GPIO 的 ESP_OK 和 Preparing light sleep。若看到 Sleep cancelled，請查看按鍵與閒置狀態。
- 每輪淺眠短按一顆 USR。Light sleep returned 的 GPIO=1 表示 GPIO 喚醒，USR 電位是返回時的快照，短按可能已放開。原生 USB 可能在睡眠時斷線，重連前的訊息可能遺失。
- Backlight after wake 是一秒後的軟體亮度，仍需目視確認。StartStation returned 只代表呼叫返回，請以 WifiBoard 的 Connected to WiFi 確認連線成功。
- 另測 USR3 持續按住超過五秒再放開，確認淺眠喚醒不會立即關機。待機後重新長按仍應可手動關機。測試兩小時自動深眠時，應能短按 USR3 重新開機。
