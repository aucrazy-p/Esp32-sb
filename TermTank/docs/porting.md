# TermTank 开发板移植指南

本指南以 [Waveshare LCD-1.54](../boards/waveshare/lcd_1.54/) 为例，适用于当前 ESP32-S3 构建。固件随发布包提供。

## 1. 核对硬件

记录完整型号、PCB 版本、原理图、厂商示例版本和启动日志。核对 Flash 与 PSRAM 的容量和总线模式、屏幕有效尺寸、像素方向、传输字节序、触控中断与复位极性、共用总线和电源时序。相同尺寸的屏幕可能使用不同的控制器。

以 [1.54 硬件核对表](../boards/waveshare/lcd_1.54/hardware.md)为例，出厂日志读到的触控 ID 为 `0xB6`，对应 CST816D。使用的组件名为 CST816S。启动先拉高 GPIO2 保持电池供电，再拉低 GPIO7 关闭功放。首次完整送帧后才打开背光。

## 2. 注册板型并验证布局

在 `boards/<厂商>/<slug>/` 中添加以下文件。目录名使用小写字母开头，可包含小写字母、数字、点、连字符和下划线。标识和转换后的 C++ 命名空间都必须唯一。

| 文件 | 用途 |
| --- | --- |
| [board.h](../boards/waveshare/lcd_1.54/board.h) | 只声明可供宿主编译的硬件与预设。模拟器从目录发现此文件。将 `lcd_1.54` 转为 `tt::boards::lcd_1_54::profile` |
| [board.json](../boards/waveshare/lcd_1.54/board.json) | 填写与目录一致的 `slug`，以及 `name`、`vendor`、`support` 和 `flash_mb` |
| [board.cpp](../boards/waveshare/lcd_1.54/board.cpp) | 实现板级硬件接口。与 `board.json` 同时存在的板型进入固件构建矩阵 |
| `sdkconfig.defaults` | 可选。按需覆盖[公共配置](../config/sdkconfig.defaults)。1.54 沿用公共配置 |

先在模拟器检查 [BoardProfile](../include/board_description.h) 的推导结果。1.54 有效区域为 27.72 × 27.72 mm，240 × 240 px，使用 CompactSquare 和 9 × 13 字格，最多 8 条鱼、12 个半单位与 6 丛水草。[功能策略](../src/core/features.h)根据键帽物理尺寸决定是否提供键盘，根据可用像素决定是否单独显示二维码。1.54 用手机输入加密网络密码。检查新板的真实配置，避免仅测试同分辨率的虚拟板。

## 3. 组装驱动

按 [BoardHal](../src/bsp/board_hal.h) 接口把引脚、总线、初始化序列和供电留在板目录。跨板共享的控制器逻辑放在 [components](../components/)。1.54 使用 ST7789、PWM 背光、CST816 和 QMI8658。触控与 IMU 共用 I²C 总线，分别上报初始化结果。可选外设失效时，检查 `BoardInitResult.caps` 与菜单、网页和存档恢复行为是否一致。

`present` 必须等传输完成后再返回，调用方随后可以复用像素缓冲区。未提供脏区信息时传输整帧。验证局部刷新时也要覆盖首次送帧、息屏唤醒和整屏切换。公共 UI、渲染与生态代码按能力和布局选择行为。

## 4. 运行软件检查

在仓库根目录执行。模拟器需 C++20 编译器，固件使用 EIM 管理的 ESP-IDF 6.1。每块板使用独立的构建目录和 sdkconfig。

```sh
python3 scripts/board_registry.py
python3 tests/check_board_abstraction.py
python3 tests/test_menu.py --board lcd_1.54 --geometry
python3 tests/crash_fuzz.py --board lcd_1.54 --asan --seeds 4 --actions 1500 --jobs 4 --timeout 600
eim run 'idf.py -B "build/lcd_1.54" "-DTT_BOARD=lcd_1.54" "-DSDKCONFIG=build/lcd_1.54/sdkconfig" build' v6.1
python3 tests/check_menu_stack.py --board lcd_1.54
```

共用驱动、布局或渲染改动还应执行[跨板回归](../tests/README.md)。全部固件构建后可运行 `python3 tests/test_render_parity.py --build-root build` 核对字形、绘线和链接位置。虚拟板仅用于宿主验证。Experimental 板参与固件构建，在 [发布脚本](../scripts/board_registry.py) 中排除。

## 5. 实机验收与 PR 检查清单

- [ ] 附硬件资料、修订号、固件标识、支持等级和维护者。等级定义见 [CONTRIBUTING](../CONTRIBUTING.md#贡献板型)。
- [ ] 附原始分辨率鱼缸、菜单、时钟和配网截图，列出控件几何检查、尺寸警告、跨板回归与栈余量。
- [ ] 核对连接设备和当前分区布局，确定是否需要保留存档。按[安装与升级说明](installation.md)选择镜像。写入完整合并镜像会覆盖存档和网络配置。
- [ ] 记录固件版本、供电方式、操作步骤、实测结果和未测项。实机验收包括边缘触控、镜像、按键与关机、顶敲、联网和持续运行。
- [ ] 用相同场景对比 `frame_us`、内存及重启记录。实机验收完成后再按维护范围评审支持等级和发布范围。
