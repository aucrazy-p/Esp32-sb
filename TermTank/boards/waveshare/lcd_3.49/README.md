# ESP32-S3-Touch-LCD-3.49 V2

固件标识 `lcd_3.49`，板上丝印为 `Rev1.1`。AXS15231B 面板原生为 172×640，TermTank 按 640×172 横屏呈现。使用 16 MiB Flash、8 MiB PSRAM 和 PWM 背光，BOOT 用于投喂。

复位与背光经 TCA9554，显示及触控参数按微雪 V2 ESP-IDF 例程。 [微雪 V2 配置源码](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.49-V2/blob/main/ESP-IDF/10_LVGL_V9_Test/main/user_config.h) · [微雪 V2 IMU 示例](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.49-V2/blob/main/ESP-IDF/03_I2C_QMI8658/main/user_config.h)

TermTank 的供电支持范围为 V2 USB 供电。接入电池后，可在菜单顶部的点数和缸容右侧查看电量估值。GPIO4（ADC1 通道 3）通过 R3 和 R15 采样电池电压，VBAT 为采样电压的 3 倍。充电芯片的 STAT 仅驱动 LED1，未接入主控。仅接 USB 时也可能显示估值。

[微雪 V2 原理图](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.49-V2/blob/main/schematic/ESP32-S3-Touch-LCD-3.49%20V2.pdf) · [微雪 V2 出厂示例的电池电压采样](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.49-V2/blob/main/ESP-IDF/11_FactoryProgram/components/adc_bsp/adc_bsp.c)
