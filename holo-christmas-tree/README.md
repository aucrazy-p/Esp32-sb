# 全息圣诞树 · ESP32-S3

![在 240 × 240 像素下由固件渲染的圣诞树](scene.png)

## 选择烧录版本

| 版本 | 适用场景 |
| --- | --- |
| [V2.21 音乐版](https://superhq221.github.io/holo-christmas-tree/music/) | 外接 I²S 功放和喇叭，循环播放《童话圣诞》。三连敲暂停或续播，四连敲后倾斜调音量。无需存储卡。 |
| [V2.17 无音乐版 · 180°](https://superhq221.github.io/holo-christmas-tree/) | 保留原来的烧录链接。只用方屏板即可体验圣诞树、雪橇和落雪。 |

[音乐版接线、操作和源码](music/README.md) · [音乐版烧录清单](music/manifest.json)

两版有各自的固件和烧录页。每次烧录会替换板子当前的程序。

用电脑上的 Chrome 或 Edge 打开烧录页，用 USB 数据线连接同款板子。核对引脚，备份需要保留的内容，然后点击「选择设备并烧录」。选中板子的串口，等待写入、回读校验和自动重启。烧录会覆盖引导程序、分区表、启动分区选择数据和应用。浏览器直接通过 USB 操作本机设备。

## 无音乐版怎么玩

将 USB 接口朝远离自己的一侧摆放。180° 版的画面、雪橇滑行和敲击落雪都按这个观看方向显示。

- 轻敲左、中、右区域，礼物盒或圣诞袜会在对应范围内随机落下。同一片天空会飘下更多雪花，每一颗随自己的速度和气流散开。
- 平时有 115 颗雪花。每次轻敲触发一阵 80 颗的雪，同时最多 350 颗。额外雪花落地后逐渐退回常态。
- 面向画面，轻轻压低右边，圣诞老人的雪橇就向右滑；压低左边则向左滑。雪橇能在空中接住礼物，也能拾取落在地上的礼物。
- 来回摇晃会触发一阵暴风雪。放稳后风势逐渐减弱。

## 适配硬件

本版以 1.3 英寸、240 × 240 的 ESP32-S3 方屏板为目标，16 MB 闪存，8 MB OPI PSRAM。相同尺寸的屏幕也可能有不同接线，烧录前请核对。

| 部件 | 已适配的配置 |
| --- | --- |
| ST7789 屏幕 | MOSI 41、SCLK 40、CS 39、DC 38、RST 42，40 MHz SPI |
| 色序与背光 | BGR，开启显示反色，GPIO 20 高电平点亮 |
| QMI8658 | I²C SDA 47、SCL 48，使用低地址，加速度计和陀螺仪 |

网页会检测芯片系列和闪存容量。屏幕接线和传感器型号需要按板卡资料核对。如果设备列表为空，请检查 USB 数据线、关闭串口监视器，再重新插拔连接。

## 无音乐版固件和源码

版本 V2.17（180°）。网页内置 esptool-js 0.7.1。每段下载文件先检查 SHA-256，写入后再核对板端 MD5。镜像位于 `firmware/`，地址、大小和摘要见 [manifest.json](manifest.json)。

可用 Arduino IDE 打开 `PointSanta/PointSanta.ino`。使用 Espressif Arduino ESP32 核心 2.0.12、TFT_eSPI 2.5.43、SensorLib 0.2.0，选择 ESP32S3 Dev Module、16 MB Flash 和 OPI PSRAM。实测的开发板选项在 `PointSanta/sketch.yaml`，屏幕引脚保存在 `PointSanta/build_opt.h`。

## 部署这个烧录页

将仓库文件发布到 GitHub，在 **Settings → Pages → Deploy from a branch** 中选择主分支和 **/(root)**，保存后使用 GitHub 显示的 HTTPS 地址。发布到其他账号或仓库名时，同步更新本文顶部的烧录链接。页面、烧录工具和固件都随仓库提供。

网页烧录使用 [Espressif esptool-js](https://github.com/espressif/esptool-js)。随附的网页工具依赖许可位于 `licenses/`。
