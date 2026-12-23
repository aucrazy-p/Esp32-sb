# Esp32-sb — TermTank 鱼缸 + 全息圣诞树 合并固件

面向 **Waveshare ESP32-S3-Touch-LCD-1.54**（ESP32-S3R8，8MB PSRAM / 16MB Flash，1.54" 240x240 ST7789 SPI + CST816 触控 + QMI8658 IMU + ES8311/ES7210 音频 + SD 卡）的二次开发。

在 [TermTank](https://github.com/eMUQI/TermTank)（ESP-IDF + C++ 的桌面鱼缸固件）里，原样移植了 [holo-christmas-tree](https://github.com/superhq221/holo-christmas-tree) 音乐版 V2.21 的 3D 点云圣诞树渲染与《童话圣诞》曲目，**同一份固件里鱼缸和圣诞树长按 BOOT 1 秒切换**，模式存 NVS 断电记忆；进入圣诞树后通过板载 ES8311 + NS4150B 自动循环播放音乐，无需外接功放。

## 目录结构

| 路径 | 说明 |
|---|---|
| `TermTank/` | 主工程（ESP-IDF，含合并后的圣诞树与桌面模拟器）。改动全部在此 |
| `TermTank/src/render/holo/` | 从 holo-christmas-tree 音乐版移植的渲染源码（`Scene` / `SceneArt` / `ArtData`）、IMA ADPCM 曲目 `Track.bin`、解码器、ES8311 播放与敲击/音量状态机 |
| `TermTank/sim/` | 桌面模拟器（HTTP 预览 + 抓帧），默认板型 `lcd_1.54` |
| `holo-christmas-tree/` | 上游圣诞树工程，仅供参考/对照（已并入 `TermTank/src/render/holo/`） |
| `flash-kit/` | 便携烧录包说明与脚本（`flash.bat`、`README.md`、合并 bin）。`espflash.exe` 与 FDT 压缩包体积大，未入库，见 `flash-kit/README.md` 自行放回 |

## 交互（lcd_1.54 板）

| 操作 | 鱼缸模式 | 圣诞树模式 |
|---|---|---|
| 长按 BOOT 1s | 切到圣诞树（棱镜开启时为退出棱镜） | 切回鱼缸 |
| 短按 BOOT / 点屏 | 投喂 / 敲玻璃 | 落礼物 + 雪阵，圣诞老人自动冲刺去接（左/中/右轮流撒，接完回中） |
| 双击 BOOT / 敲玻璃 | 惊散鱼群 | 暴风雪 |
| 短按 KEY（GPIO4，`+/KEY`） | — | 暂停 / 续播音乐（右上角 ▶/⏸ 徽章） |
| 长按 KEY 1s | — | 音量 +1 档（1→5 循环，显示 5 段音量条，默认 1 档最小），存 NVS |
| 倾斜机身（裸板） | — | 控雪橇 + 风向（自动冲刺期间由礼物接管） |
| PWR 熄屏 | — | 自动静音并关闭功放 |

KEY 与 BOOT、PWR 完全独立，音乐控制不再依赖连击或倾斜。装上棱镜罩（无法倾斜/触摸）时，只按 BOOT 撒礼物即可让圣诞老人自己跑过去接，不依赖任何 IMU 或触控输入。

## 编译（Windows）

工具链：ESP-IDF v6.1.1（ESP32-S3）。本机装在 `D:\Espressif`（EIM CLI），其他电脑用 [ESP-IDF 安装器](https://dl.espressif.com/dl/eim/) 装 v6.1.1 即可。

```powershell
# 激活 ESP-IDF 环境后，在 TermTank/ 下：
idf.py -B build/lcd_1.54 -DTT_BOARD=lcd_1.54 -DSDKCONFIG=build/lcd_1.54/sdkconfig build
python tests/check_menu_stack.py --board lcd_1.54
python scripts/build_merged_bins.py --board lcd_1.54   # 生成可 0x0 烧录的 merged.bin 和发布 zip
```

注意：PowerShell 下 `-D` 参数建议用数组传（`@('-DTT_BOARD=lcd_1.54',...)`），否则会被解析吞掉。

## 桌面模拟器（无需硬件）

需要 MinGW-w64 GCC（本机用 w64devkit，`D:\Espressif\w64devkit\w64devkit\bin\g++.exe`）：

```bash
cd TermTank
python sim/run.py --port 18766 --rebuild
# 浏览器打开 http://127.0.0.1:18766/
```

模拟器默认板型 `lcd_1.54`（240x240）。前端有「切换场景」按钮；API 上对应 `/api/board`（切 lcd_1.54）、`/api/action scene`（切鱼缸/圣诞树）、`/api/action xmas_knock` / `xmas_pause` / `xmas_volume`（验证徽章与音量条）。模拟器不含 ES8311 音频硬件，音乐播放仅在实机生效。

## 烧录

见 `flash-kit/README.md`：`flash.bat COMx`（基于 espflash，自动探串口）+ 合并 bin 从 `0x0` 烧，或用乐鑫 Flash Download Tool 手动烧（ESP32-S3 / Develop / UART / 0x0 / 80MHz / DIO / 16MB / DoNotChgBin / 460800）。也可以直接 `idf.py -p COMx flash`。

## 实现要点

- 圣诞树直接复用 TermTank 的 RGB565 `Canvas` 帧缓冲（双方都是标准 RGB565，无需交换 R/B，保留 `TT_HOLO_SWAP_RB` 开关）。
- 关键改动文件：`src/app/app_frame.{h,cpp}`（`SceneMode`、`draw_christmas()`、`set_scene()/toggle_scene()`、`christmas_key()`）、`src/render/holo/Scene.cpp`（在原 `ride()` 上增加追礼物 PD 控制与回中，棱镜罩下按 BOOT 撒礼物即自动冲刺接礼物）、`src/main.cpp`（按键/触控/倾斜/敲玻璃分发，BOOT 轮流左/中/右撒礼物）、`src/ui/buttons.h`（BOOT 长按 1s → `TogglePrism` 在 `main.cpp` 按棱镜状态解释为切场景/退棱镜；KEY 短按/长按 → `key_tap`/`key_long`）、`src/bsp/button_sampler.h` + `src/bsp/board_hal.h`（`ButtonSample::key` 5ms 防抖采样）、`boards/waveshare/lcd_1.54/board.cpp`（KEY=GPIO4 初始化与读取）、`src/sys/storage_nvs.*`（模式与音量持久化，音量键 `music_volume_v3`，默认 1/5 档）、`sim/sim_bridge.cpp`（新增 `read_tilt()`）。
- 音乐实现：`render/holo/ChristmasAudio.{h,cpp}`（ES8311 寄存器初始化 + ESP-IDF v6 I2S TX 48kHz/16bit + FreeRTOS 播放任务，仅 `TT_BOARD=lcd_1.54` 时启用 `TT_HOLO_AUDIO`；引脚 MCLK=8 / BCLK=9 / LRCK=10 / DOUT=12 / PA_CTRL=7 / I2C=41,42 地址 0x18；5 档数字增益 5%/15%/30%/50%/70%，默认 1 档（5%））、`render/holo/MusicStream.h`（IMA ADPCM 解码并插值到 48kHz）、`render/holo/Track.bin`（647,168 字节曲目，由 `target_add_binary_data` 嵌入）、`render/holo/ChristmasMusic.{h,cpp}`（KEY 短按暂停、长按循环调音量、RGB565 徽章）。其他板型与模拟器自动退化为无音频实现。
- 鱼缸 12 种生物默认全部开放：去掉了原上游的解锁/◆ 积分门槛，投放仅受缸容与数量上限约束；`src/core/ecosystem.cpp` 中 `kAllSpecies`、`fish_stock_cost()` 恒 0，`restore()` 会把旧存档的 `unlocked_mask` 自动升级为全解锁而不丢失已有鱼/水草，HUD 与菜单不再显示积分。
- 长按阈值为 `src/ui/buttons.h` 的 `kLongHoldUs = 1'000'000`；想改手感（比如改双击 BOOT 切换）改这里和 `main.cpp` 的分发即可。

## 历史

- 原上游：`eMUQI/TermTank`，`superhq221/holo-christmas-tree`。本仓库是把两者合并后的工作副本（不再走原 upstream 的 git 历史）。
