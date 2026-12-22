# 板型支持表

支持等级取自各板型 `board.json` 的 `support` 字段，维护范围与验证要求见[贡献指南](../CONTRIBUTING.md#贡献板型)。[板型注册脚本](../scripts/board_registry.py)将具备 `board.cpp` 的板型纳入固件构建，发布包仅包含其中的 `Official` 和 `Community` 板型。

| 板型 | 标识 | 支持等级 | 适用范围 |
| --- | --- | --- | --- |
| [ESP32-S3-Touch-AMOLED-2.16](../boards/waveshare/amoled_2.16/README.md) | `amoled_2.16` | Official | 480 × 480 方屏 |
| [ESP32-S3-Touch-AMOLED-1.75C](../boards/waveshare/amoled_1.75c/README.md) | `amoled_1.75c` | Official | 466 × 466 圆屏 |
| [ESP32-S3-Touch-LCD-1.54](../boards/waveshare/lcd_1.54/README.md) | `lcd_1.54` | Official | 仅触控版，电池供电时的关机操作见下文 |
| [ESP32-S3-Touch-LCD-3.49 V2](../boards/waveshare/lcd_3.49/README.md) | `lcd_3.49` | Official | 仅支持 PCB 丝印为 `Rev1.1` 的 V2 版，使用 USB 供电 |
| [Virtual Compact Square 240](../boards/virtual/compact_240/README.md) | `compact_240` | Experimental | 仅限模拟器 |
| [Virtual Square 360](../boards/virtual/virtual_360/README.md) | `virtual_360` | Experimental | 仅限模拟器 |

## LCD 1.54 电池供电

长按 `PWR` 后松开，固件会先保存鱼缸。存档成功后，固件拉低 GPIO2，释放电池供电保持信号。电池供电下的存档与关机流程尚未实机验证。
