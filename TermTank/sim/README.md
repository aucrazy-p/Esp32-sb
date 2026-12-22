# TermTank 本地模拟器

不接开发板也可以在浏览器中养鱼、切换主题和测试触摸菜单。模拟器与固件共用生态、绘制和触控代码。网络连接和传感器输入由电脑模拟。

## 依赖

需要 Python 3.10+、支持 C++20 的 `g++` 或 `clang++`，以及浏览器。模拟器使用 Python 标准库。浏览器自动化另需 Playwright。

- Windows 可用 [MSYS2 UCRT64 的 GCC](https://packages.msys2.org/package/mingw-w64-ucrt-x86_64-gcc)。从 UCRT64 终端执行 `pacman -S --needed mingw-w64-ucrt-x86_64-gcc`。安装在默认路径时模拟器可以自动找到编译器。其他路径可将编译器的 `bin` 加到 `PATH`。
- Linux 将 `python3` 和 `g++` 或 `clang++` 安装到 `PATH`。例如，在 Debian 或 Ubuntu 上执行 `sudo apt install python3 g++`。
- macOS 用 `xcode-select --install` 安装 Apple Clang，并确保 `python3` 可用。

## 快速启动

在仓库根目录运行。Windows PowerShell 使用：

```powershell
python sim/run.py --port 18766
```

Linux 和 macOS 使用：

```bash
python3 sim/run.py --port 18766
```

启动后在浏览器打开 `http://127.0.0.1:18766/`。

- **自动增量重编**：每次启动 `sim/run.py` 会检测 `src/`、`include/`、`sim/` 的文件时间戳，只要有 C++ 源码变动会重新编译宿主动态库。Windows、Linux 和 macOS 分别生成 `sim/build/libtermtank_sim.dll`、`sim/build/libtermtank_sim.so` 和 `sim/build/libtermtank_sim.dylib`。
- **强制重编**：在启动命令后加 `--rebuild`。

在模拟器的「系统 → 网络」连接开放的 `Cafe_Guest` 后，访问网页控制台 `/console/`。配对码出现在模拟器画面。启动时传入 `--save-dir sim/build/save` 可按板型保存鱼缸、设置、配对令牌和开机引导进度。使用新存档目录时，每款板型首次启动会显示语言选择页。点选语言后，点击「重置冷启动」可验证是否直接进入鱼缸。未指定存档目录时，模拟器跳过开机引导，直接进入鱼缸。

## 主要功能

1. **注册板型即时切换（无需重编）**，支持等级与验证范围见[板型支持表](../docs/boards.md)
   - `AMOLED-2.16`：`480 × 480`（方屏圆角表框，物理尺寸约 `39.0 × 39.0 mm`，~313 PPI）
   - `AMOLED-1.75C`：`466 × 466`（圆形表框裁切，物理直径约 `44.5 mm`，~266 PPI）
   - `LCD-3.49`：`640 × 172`（超宽表框，物理尺寸约 `85.5 × 23.0 mm`，~190 PPI）
   - `LCD-1.54`：`240 × 240`（`27.72 × 27.72 mm`，CompactSquare 小方屏）
   - `Compact-240`：`240 × 240`（`27.72 × 27.72 mm`，CompactSquare 虚拟板型）
   - `Square-360`：`360 × 360`（虚拟 `45 × 45 mm`，无亮度调节、实体键或 IMU）

2. **真实物理尺寸与触控人体工学标尺**
   - **`1:1 物理尺寸` / `1× 像素` / `1.5× 放大`**：支持按当前显示器 CSS PPI（内置 `MacBook 127` / `27" 4K 110` / `普通屏 96` 快捷预设与滑杆）将画面缩放到与真实硬件面板一致的毫米尺寸，用于检验字号可读性。
   - **`9mm 手指触点模拟圈`**：按物理毫米比例在光标处绘制直径 9mm 的半透明指肚覆盖圈，在任意缩放倍率下都能直观检验按钮热区是否容易误触或点不中。
   - **`显示底部唤出热区`**：用虚线框标出当前固件 `Gestures` 判定的底部菜单唤出区域。

3. **快捷调试按钮（直通 C++ 状态）**
   - `开/关触控菜单`、`桌面时钟`、`分光棱镜`、`敲棱镜顶面`、`点数 +50`、`长满水草 (65%)`、`触发整点潜艇`、`快进 5 分钟`、`重置冷启动`。

支持电量显示的板型可在打开菜单后点击「切换菜单电量」，依次查看 80%、低电量、充电、满电和无读数五种状态。LCD 3.49 V2 跳过充电状态。

在快捷调试区输入 TT 串口指令并点击发送，可用固件的同一套协议解析器验证外设效果。

## 架构说明

| 文件 | 作用 |
| :--- | :--- |
| `src/app/app_frame.*` | 与 ESP32 固件共用的输入分发、时钟与设置应用、生态步进和画面合成 |
| `src/ui/gestures.h` | 触摸手势状态机和 `AquariumClock` |
| `sim/sim_bridge.cpp` | 将真实固件代码与轻量 `NetworkClock` 宿主机桩链接为 C ABI 动态库 |
| `sim/stubs/esp_err.h`, `sim/stubs/nvs.h` | 仅提供编译宿主机动态库所需的最小 ESP-IDF 类型定义 |
| `sim/run.py` | 自动构建宿主动态库并以 HTTP/1.1 长连接（`TCP_NODELAY`）推送原始 RGB565 帧与接收触摸/调试指令 |
| `sim/index.html` | 本地工作台前端，查表解码 RGB565 至 Canvas 并提供缩放、触点模拟圈与菜单热区提示 |

## 回归测试

菜单全路径、压力回放和 ESP32-S3 栈检查的运行方法见[菜单回归测试](../tests/README.md)。
