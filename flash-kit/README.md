# flash-kit —— TermTank + 全息圣诞树 合并固件「拷贝即烧」包

适用板子：**Waveshare ESP32-S3-Touch-LCD-1.54**（240×240 触摸屏，16MB Flash）
固件：TermTank v1.1.0 鱼缸 + 全息圣诞树音乐版（长按 BOOT 1 秒切换，进入圣诞树自动循环播放《童话圣诞》）
不需要安装 ESP-IDF / Arduino / Python，**整个文件夹拷到 U 盘或另一台 Windows 电脑即可**。

## 文件清单

| 文件 | 说明 |
|---|---|
| `flash.bat` | 一键烧录脚本，双击运行（推荐） |
| `espflash.exe` | 便携单文件烧录器（Rust `espflash` v4.7.0，Windows x64，约 17 MB，无需安装） |
| `termtank_v1.1.0_lcd_1.54_merged.bin` | 合并固件镜像（2,469,024 字节，烧到 `0x0`） |
| `flash_download_tool\flash_download_tool_3.9.11.exe` | 乐鑫官方 GUI 烧录工具 v3.9.11（约 26 MB，免安装），与 `flash.bat` 二选一即可 |

校验值（可选，用 `certutil -hashfile 文件名 SHA256` 核对）：

```
termtank_v1.1.0_lcd_1.54_merged.bin
SHA-256: 3025877ac3c18b3c60355419e6494c1f467d2e7ea5e276fbd073842e5b1d15f7

espflash.exe
SHA-256: 9fc8f3ace81e3180d2ba0b72c31a81e3f47ac580e3c9667954b58016d7a3fd87

flash_download_tool\flash_download_tool_3.9.11.exe
SHA-256: 193f4f4113e5f315ad19175dd33456ba632801699f5b67e52ce164f11d7a54ca
```

## 烧录步骤

1. 用 **USB-C 线**把板子接到电脑（Windows 10/11 原生 USB 免驱，一般几秒后出现 COM 口）。
2. **双击 `flash.bat`**。
3. 脚本会自动找串口并烧录；看到 **`[OK] Flash completed`** 就完成了，板子自动重启。

整个烧录过程离线可用（已禁用 espflash 联网检查更新），耗时约 10～30 秒。

### 手动指定串口 / 命令行

若电脑上有多个串口，或想手动指定：

```bat
flash.bat COM5
```

等价于直接运行：

```bat
espflash.exe write-bin --port COM5 -S --chip esp32s3 --non-interactive 0x0 termtank_v1.1.0_lcd_1.54_merged.bin
```

不带 `--port` 时会自动探测；只接一块板子时最省事。COM 口可在「设备管理器 → 端口 (COM 和 LPT)」查看。

## 方法二：Flash Download Tool（乐鑫官方 GUI，备用）

`flash.bat` 和下面是两条独立的路，**任选其一**，烧的是同一个 `merged.bin`：

1. 双击 `flash_download_tool\flash_download_tool_3.9.11.exe`（首次启动稍慢，会自动在同目录生成 `configure`/`logs` 等文件夹）。
2. 左上角设置：**ChipType = `ESP32-S3`**，**WorkMode = `Develop`**，**LoadMode = `UART`**。
3. 第一行点 `...` 选中 `termtank_v1.1.0_lcd_1.54_merged.bin`，右侧地址填 **`0x0`**，并勾上该行最左边的复选框。
4. 下方烧录参数：**SPI SPEED = `80MHz`**，**SPI MODE = `DIO`**，**FLASH SIZE = `16MB`**；建议勾选 **`DoNotChgBin`**（保持镜像原样）。
5. 右下角 **COM** 选板子的串口，**BAUD** 选 `460800`（不稳就 `115200`）。
6. 点 **START**，等进度走完出现绿色 **FINISH**，按一下板子复位或重新插拔电源。

> 这些参数与镜像构建时一致（DIO / 80MHz / 16MB / offset 0x0）。如果界面里 `SPI SPEED` / `SPI MODE` 是灰的改不了，保持默认即可，因为镜像头部已固化正确参数。

## 烧录后怎么玩

| 操作 | 鱼缸模式（默认） | 全息圣诞树模式 |
|---|---|---|
| **长按 BOOT 1 秒** | 切到圣诞树 | 切回鱼缸 |
| 短按 BOOT / 点屏 | 投喂 / 水波纹 | 落礼物 + 局部雪阵，圣诞老人自动冲刺去接（左/中/右轮流撒，接完回中） |
| 双击 BOOT / 敲玻璃 | 惊散鱼群 | 暴风雪 |
| **短按 KEY（`+/KEY`）** | — | 暂停 / 续播音乐（右上角显示 ▶ / ⏸） |
| **长按 KEY 1 秒** | — | 音量 +1 档（1→5 循环，显示 5 段音量条，默认 1 档最小），存 Flash |
| 倾斜板子（裸板） | 棱镜模式 | 控雪橇 + 风向（自动冲刺期间由礼物接管） |
| PWR | 熄屏 / 亮屏 | 熄屏 / 亮屏（熄屏时自动静音） |

> 烧录会清空原有设置和存档（全新安装）；默认开机是鱼缸，长按 BOOT 切圣诞树，切换后的模式会记入 Flash，断电不丢。圣诞树音乐使用板载 ES8311 + NS4150B 喇叭，进入圣诞树后自动循环播放《童话圣诞》（53 秒），默认音量 1/5 档（最小档，5% 数字增益），需要更响就长按 KEY 逐档加，无需外接功放。
>
> 装上棱镜罩后无法倾斜或触摸屏幕也没关系：短按 BOOT 会在左/中/右轮流撒礼物，圣诞老人自动冲刺过去接，接完回到中间，全程只用实体键。

## 常见问题

- **`No serial ports could be detected` / 找不到串口**：先按住 **BOOT** 不松，插 USB-C，等 1～2 秒再松手，然后重新双击 `flash.bat`；换一根**能传数据**的 USB 线（有些线只能充电）；换电脑上的另一个 USB 口。
- **设备管理器里有黄色感叹号**：装微雪文档里的 CH343 驱动（如该板对应端口是 UART 桥接时）。原生 USB 口通常不需要。
- **第一次双击弹出「Windows 已保护你的电脑」或杀软拦截**：这是未签名下载 exe 的常规提示，点「更多信息 → 仍要运行」；三个 exe 的校验值见上表（`flash_download_tool_3.9.11.exe` 直接来自乐鑫官网 `dl.espressif.com`）。
- **烧到一半失败**：确认线没松，重跑 `flash.bat` 即可（合并镜像从 `0x0` 整包重写，可反复烧，不会变砖）。
- **脚本提示 First attempt failed, retrying... 后成功**：正常现象，是尝试用 USB-JTAG 复位序列连接，成功即可。
- **想恢复官方/原版固件**：回微雪固件社区用网页烧录，或把对应版本的合并 bin 同样从 `0x0` 写入。

## 原理（备查）

`termtank_v1.1.0_lcd_1.54_merged.bin` 是 ESP-IDF 的 `merge-bin` 产物：bootloader（`0x0`）+ 分区表（`0x8000`）+ ota_data（`0x10000`）+ 主程序（`0x20000`）已拼成一个连续镜像，所以**只要一个文件、从 0x0 一次写入**即可。烧录参数为 DIO / 16MB / 80MHz（已包含在镜像内）。
