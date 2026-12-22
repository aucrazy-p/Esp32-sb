# Waveshare ESP32-S3-Touch-LCD-1.54

| 项目 | 配置 |
| --- | --- |
| 显示 | ST7789，240 × 240，27.72 × 27.72 mm，SPI2 40 MHz Mode 3 |
| 触控 | CST816D，I²C 地址 `0x15`，使用 Espressif CST816S 组件 |
| IMU | QMI8658，与触控共用 400 kHz I²C 0 |
| 存储 | 16 MiB Flash，8 MiB 八线 PSRAM |
| 按键 | BOOT 投喂、双击敲玻璃、长按切换棱镜。PWR 短按切换屏幕，电池供电时长按后松开，固件仅在存档成功后拉低 GPIO2，详见[关机限制](../../../docs/boards.md#lcd-154-电池供电) |
| 电源 | GPIO2 保持电池供电，GPIO7 禁用功放 |

硬件引脚与初始化顺序来自 [1.54 硬件核对](hardware.md) 和 [Waveshare 出厂示例 `cf676aa6`](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54/tree/cf676aa6351b7580c79f6d50a1a296a68e149273/examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory)。

用 EIM 启用项目现用 ESP-IDF 6.1 后，从仓库根目录构建。

```powershell
idf.py -B build/lcd_1.54 -DTT_BOARD=lcd_1.54 -DSDKCONFIG=build/lcd_1.54/sdkconfig build
python tests/check_menu_stack.py --board lcd_1.54
```

在[发布包](https://github.com/eMUQI/TermTank/releases/latest)中选择 `lcd_1.54` 固件。首次安装使用合并镜像，已有存档请按[保留存档升级](../../../docs/installation.md#保留存档升级)核对双 6 MiB 应用槽分区表并写入升级文件。
