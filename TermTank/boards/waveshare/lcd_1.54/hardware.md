# ESP32-S3-Touch-LCD-1.54 硬件核对

适用 Waveshare 触摸版。板图共 1 页，标题栏为 `ESP32-S3-LCD-1.54`。示例文件与行号固定在 Waveshare 官方仓库提交 `cf676aa6`。 [原理图]、[Waveshare 官方示例][示例提交]

## LCD

| 项目 | 核对值 | 出处 |
| --- | --- | --- |
| 面板与接口 | ST7789，1.54 英寸，240 × 240，4 线 SPI，MISO 未接 | [原理图]第 1 页 LCD 区 J8、[`01_factory/main/main.c` 第 35–37 行][面板尺寸]、[`bsp_display.h` 第 12–21 行][LCD 引脚]、[`bsp_display.c` 第 48–58 行][LCD 初始化] |
| SCLK | GPIO38，`LCD_CLK`，出厂示例 Mode 3 下空闲为高，上升沿采样 | [原理图]第 1 页 GPIO 表、J8 第 5 脚、[`bsp_display.h` 第 12–21 行][LCD 引脚]、[`bsp_display.c` 第 37–45 行][LCD SPI] |
| MOSI | GPIO39，`LCD_DIN`，串行数据线 | [原理图]第 1 页 GPIO 表、J8 第 4 脚、[`bsp_display.h` 第 12–21 行][LCD 引脚] |
| CS | GPIO21，`LCD_CS`，低有效 | [原理图]第 1 页 GPIO 表、J8 第 6 脚、[`bsp_display.c` 第 37–45 行][LCD SPI]、[ESP-IDF SPI LCD 配置][LCD SPI 极性] |
| DC | GPIO45，`LCD_DC`，低电平发命令，高电平发数据 | [原理图]第 1 页 GPIO 表、J8 第 2 脚、[`bsp_display.c` 第 37–45 行][LCD SPI]、[ESP-IDF SPI LCD 配置][LCD SPI 极性] |
| RST | GPIO40，`LCD_RST`，低电平复位，R1 以 10 kΩ 下拉 | [原理图]第 1 页 GPIO 表、LCD 区 R1、J8 第 3 脚、[`bsp_display.c` 第 48–58 行][LCD 初始化]、[`esp_lcd_panel_st7789.c` 第 112–126 行][LCD 复位极性] |
| 背光 | GPIO46，`LCD_BL`，高电平点亮，经 Q1 驱动 `LED_K`。R8 以 10 kΩ 下拉，上电未驱动时熄灭 | [原理图]第 1 页 GPIO 表、LCD 区 Q1/R7/R8、[`05_lvgl_example/main/main.c` 第 29–44 行][LVGL 时钟与背光]、[第 143–150 行][LVGL 背光开启] |
| SPI 时钟与模式 | `SPI2_HOST`，40 MHz。`01_factory` 与 `06_esp-brookesia` 的初始化代码用 Mode 3，`05_lvgl_example` 用 Mode 0，三者均配置 40 MHz。以出厂示例的 Mode 3 为记录基准 | [`bsp_display.h` 第 10–16 行][LCD SPI 宏]、[`bsp_display.c` 第 37–45 行][LCD SPI]、[`06_esp-brookesia` BSP 第 375–386 行][Brookesia LCD]、[`05_lvgl_example/main/main.c` 第 29 行][LVGL 时钟与背光]、[第 118–125 行][LVGL SPI] |
| 默认方向与偏移 | 出厂示例为 0°，`swap_xy=false`、`mirror_x=false`、`mirror_y=false`，`x_gap=0`、`y_gap=0` px。示例保留 ST7789 驱动的零偏移 | [`01_factory/main/main.c` 第 35–37 行][面板尺寸]、[第 319–340 行][LCD 方向]、[`bsp_display.c` 第 48–58 行][LCD 初始化]、[ESP-IDF 5.5.1 ST7789 驱动第 72–95 行][LCD 默认值]、[第 205–211 行][LCD 偏移] |

## 触控与 IMU

| 项目 | 核对值 | 出处 |
| --- | --- | --- |
| 共用 I²C 总线 | 官方出厂示例使用 I²C 0。SDA = GPIO42（`TP_SDA`、`IMU_SDA`），SCL = GPIO41（`TP_SCL`、`IMU_SCL`）。R22、R15 各以 4.7 kΩ 上拉到 3V3，触控与 IMU 示例均配置 400 kHz | [原理图]第 1 页 GPIO 表、IMU 区 R22/R15、LCD 区 J8 第 12–13 脚、[`bsp_i2c.h` 第 7–9 行][I2C 端口]、[`bsp_touch.c` 第 15–23 行][触控初始化]、[`bsp_qmi8658.c` 第 63–75 行][IMU 初始化] |
| 触控 I²C 地址 | `0x15`（7 位） | [Arduino `08_lvgl_arduino_v8.ino` 第 129–137 行][Arduino 触控]、[`CSTxxxConstants.h` 第 33–34 行][触控地址] |
| 触控 INT | GPIO48，`TP_INT`。Arduino 示例监听下降沿。R5 在图中标为 `NC/10K` | [原理图]第 1 页 GPIO 表、LCD 区 J8 第 14 脚及 R5、[Arduino `08_lvgl_arduino_v8.ino` 第 32–38 行][触控 IRQ 与复位]、[第 129–137 行][Arduino 触控] |
| 触控 RST | GPIO47，`TP_RST`，低有效，R3 以 10 kΩ 下拉 | [原理图]第 1 页 GPIO 表、LCD 区 J8 第 15 脚及 R3、[Arduino `08_lvgl_arduino_v8.ino` 第 32–38 行][触控 IRQ 与复位]、[`TouchClassCST816.cpp` 第 80–88 行][触控复位] |
| 触控控制器实际料号 | 已测试的触控版样机使用 CST816D，启动日志中的 IC ID 为 `182`（`0xB6`） | [`TouchClassCST816.cpp` 第 37–45 行][触控 ID]、[第 177–189 行][触控型号映射] |
| QMI8658 地址 | `0x6B`（7 位）。U4 的 `SDO/SA0` 接 GND，`CS` 接 3V3。Waveshare 的出厂示例和 Arduino 示例均选 `0x6B`，与 TermTank 驱动相同 | [原理图]第 1 页 IMU 区 U4 第 1、12–14 脚、[`bsp_qmi8658.h` 第 5 行][IMU 地址]、[Arduino `03_qmi8658_example.ino` 第 56–65 行][Arduino IMU]、[`QMI8658Constants.h` 第 33–34 行][Arduino IMU 地址]、[TermTank QMI8658 驱动](../../../components/motion/qmi8658/qmi8658.h) |

公开板图止于 J8 的 `TP_*` 网络，未标注触控芯片料号。Waveshare 相关资料页列出 CST816T 手册，出厂示例使用 `esp_lcd_touch_cst816s` 组件。实机日志的 `CST816S` 是组件的日志标签，`IC id` 是从寄存器 `0xA7` 读出的值。随 Arduino 示例发布的驱动将 `0xB4` 映射为 CST816S、`0xB5` 映射为 CST816T、`0xB6` 映射为 CST816D。 [原理图]第 1 页 LCD 区 J8、[Waveshare 相关资料][资料页]、[出厂示例依赖][触控组件]、[Espressif 驱动的日志标签][触控日志标签]、[寄存器读取与日志输出][触控日志读数]、[Arduino 型号映射][触控型号映射]

Waveshare 资料页所链 QMI8658C Rev 0.6 的 §12.2 所列地址极性与出厂示例有出入。QST Rev A 的 §16.3.1 确认 `SA0` 接地对应 `0x6B`，与板图接法及两份板级示例一致。 [Rev 0.6 §12.2][IMU 手册旧版]、[Rev A §16.3.1][IMU 手册]

## 按键、电源、存储与音频

| 项目 | 核对值 | 出处 |
| --- | --- | --- |
| BOOT | GPIO0，`KEY_MINUS`，Key1 按下接地，低有效。R9 以 10 kΩ 上拉到 3V3，内部上拉可关闭 | [原理图]第 1 页 GPIO 表、Core 区 Key1/R9、[`01_factory/main/main.c` 第 170–189 行][按键初始化] |
| PWR | GPIO5，`KEY_PWR`，低有效。Key3 经 D3 将 GPIO5 输入拉低，R14 以 10 kΩ 上拉到 3V3，内部上拉可关闭。Key3 同时经 D5 控制电池开关 Q2。按键检测信号直接送主控 GPIO | [原理图]第 1 页 GPIO 表、BAT 区 Key3/R14/D3/D5/Q2、[`01_factory/main/main.c` 第 170–189 行][按键初始化] |
| PLUS | GPIO4，`KEY_PLUS`，Key2 按下接地，低有效。R11 以 10 kΩ 上拉到 3V3，内部上拉可关闭 | [原理图]第 1 页 GPIO 表、Core 区 Key2/R11、[`01_factory/main/main.c` 第 170–189 行][按键初始化] |
| 电池供电自锁 | 需要。按下 PWR 后 Q2 导通。固件将 GPIO2（`BAT_EN`）拉高，经 R26 驱动 T1 持续拉低 Q2 栅极，松开 PWR 后维持电池供电。出厂示例关机时将 GPIO2 拉低 | [原理图]第 1 页 GPIO 表、BAT 区 `BAT_EN`/D5/Q2/T1/R23/R26/R28、[`bsp_power_manager.c` 第 14–16 行][电源引脚]、[第 74–84 行][电源自锁]、[第 191–203 行][电源开关] |
| 电池电压 ADC | GPIO1，`BAT_ADC`，ADC1 通道 0。R27（200 kΩ）和 R32（100 kΩ）分压，`BAT_ADC = VBAT / 3` | [原理图]第 1 页 GPIO 表、BAT 区 `VBAT`/`BAT_ADC`/R27/R32、[`bsp_power_manager.c` 第 14–16 行][电源引脚]、[第 87–109 行][ADC 初始化]、[第 124–131 行][ADC 换算] |
| 电源芯片 | J3 接 `VBAT`/GND。U6 ETA6098 为电池充电芯片，U5 TMI3112H 将 `VSYS` 降压至 3.3 V。U6 的 `CHG_STAT` 接 GPIO3 | [原理图]第 1 页 BAT 区 U6/J3、Power 区 U5、GPIO 表、[`bsp_power_manager.c` 第 14–16 行][电源引脚] |
| PSRAM | U1 ESP32-S3R8 封装内 8 MB，八线 Octal SPI | [原理图]第 1 页 Core 区 U1、[`06_esp-brookesia/sdkconfig.defaults` 第 6–10 行][示例 PSRAM]、[乐鑫 ESP32-S3 原理图设计指南][PSRAM 线宽] |
| Flash | U3 W25Q128JVSIQ，外置 128 Mbit（16 MiB）。官方示例配置 `CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y` | [原理图]第 1 页 Core 区 U3、`SPICS0`/`SPICLK`/`SPID`/`SPIQ`、[`06_esp-brookesia/sdkconfig.defaults` 第 1–3 行][示例 Flash] |
| 功放 NS4150B | GPIO7（`PA_CTRL`）经 R52（0 Ω）接 U9 第 1 脚 `CTRL`，高电平使能。R53（10 kΩ）下拉至 AGND，GPIO 未驱动时功放默认关闭 | [原理图]第 1 页 GPIO 表、PA 区 U9/R52/R53、[`bsp_codec.c` 第 29 行][功放 GPIO]、[`06_esp-brookesia` BSP 第 303–308 行][功放极性] |

[原理图]: https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.54/ESP32-S3-LCD-1.54-Schematic.pdf#page=1
[示例提交]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/commit/cf676aa6351b7580c79f6d50a1a296a68e149273
[资料页]: https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.54/Resources-And-Documents#3-technical-manuals
[面板尺寸]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/main/main.c#L35-L37
[LCD SPI 宏]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_display.h#L10-L16
[LCD 引脚]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_display.h#L12-L21
[LCD SPI]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_display.c#L37-L45
[LCD 初始化]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_display.c#L48-L58
[LCD 方向]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/main/main.c#L319-L340
[LCD SPI 极性]: https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/lcd/spi_lcd.html#api-reference
[LCD 复位极性]: https://github.com/espressif/esp-idf/blob/v5.5.1/components/esp_lcd/src/esp_lcd_panel_st7789.c#L112-L126
[LCD 默认值]: https://github.com/espressif/esp-idf/blob/v5.5.1/components/esp_lcd/src/esp_lcd_panel_st7789.c#L72-L95
[LCD 偏移]: https://github.com/espressif/esp-idf/blob/v5.5.1/components/esp_lcd/src/esp_lcd_panel_st7789.c#L205-L211
[LVGL 时钟与背光]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/05_lvgl_example/main/main.c#L29-L44
[LVGL 背光开启]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/05_lvgl_example/main/main.c#L143-L150
[LVGL SPI]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/05_lvgl_example/main/main.c#L118-L125
[Brookesia LCD]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/06_esp-brookesia/components/esp32_s3_touch_lcd_1_54/esp32_s3_touch_lcd_1_54.c#L375-L386
[I2C 端口]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_i2c.h#L7-L9
[触控初始化]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_touch.c#L15-L23
[触控地址]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/libraries/SensorLib/src/REG/CSTxxxConstants.h#L33-L34
[触控 IRQ 与复位]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/examples/08_lvgl_arduino_v8/08_lvgl_arduino_v8.ino#L32-L38
[Arduino 触控]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/examples/08_lvgl_arduino_v8/08_lvgl_arduino_v8.ino#L129-L137
[触控组件]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/main/idf_component.yml#L4-L6
[触控复位]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/libraries/SensorLib/src/touch/TouchClassCST816.cpp#L80-L88
[触控 ID]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/libraries/SensorLib/src/touch/TouchClassCST816.cpp#L37-L45
[触控型号映射]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/libraries/SensorLib/src/touch/TouchClassCST816.cpp#L177-L189
[触控日志标签]: https://github.com/espressif/esp-bsp/blob/850ee485e9b03c32bc2a2bbc433dbfe98c132a6d/components/lcd_touch/esp_lcd_touch_cst816s/esp_lcd_touch_cst816s.c#L20-L25
[触控日志读数]: https://github.com/espressif/esp-bsp/blob/850ee485e9b03c32bc2a2bbc433dbfe98c132a6d/components/lcd_touch/esp_lcd_touch_cst816s/esp_lcd_touch_cst816s.c#L194-L203
[IMU 初始化]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_qmi8658.c#L63-L75
[IMU 地址]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_qmi8658.h#L5
[Arduino IMU]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/examples/03_qmi8658_example/03_qmi8658_example.ino#L56-L65
[Arduino IMU 地址]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/Arduino-3.2.0/libraries/SensorLib/src/REG/QMI8658Constants.h#L33-L34
[IMU 手册旧版]: https://files.waveshare.com/wiki/common/QMI8658C.pdf#page=59
[IMU 手册]: https://www.qstcorp.com/upload/pdf/202210/13-52-27%20QMI8658C%20Datasheet%20Rev%20A%20%281%29.pdf#page=84
[按键初始化]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/main/main.c#L170-L189
[电源引脚]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_power_manager.c#L14-L16
[电源自锁]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_power_manager.c#L74-L84
[电源开关]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_power_manager.c#L191-L203
[ADC 初始化]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_power_manager.c#L87-L109
[ADC 换算]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_power_manager.c#L124-L131
[示例 PSRAM]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/06_esp-brookesia/sdkconfig.defaults#L6-L10
[示例 Flash]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/06_esp-brookesia/sdkconfig.defaults#L1-L3
[PSRAM 线宽]: https://docs.espressif.com/projects/esp-hardware-design-guidelines/zh_CN/latest/esp32s3/schematic-checklist.html#flash-psram
[功放 GPIO]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp/bsp_codec.c#L29
[功放极性]: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/blob/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/06_esp-brookesia/components/esp32_s3_touch_lcd_1_54/esp32_s3_touch_lcd_1_54.c#L303-L308
