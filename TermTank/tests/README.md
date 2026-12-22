# TermTank 测试

在仓库根目录运行。Host 测试使用现有 C++ 模拟器和 Python 3.10+ 标准库，按需重编，无需手动启动 HTTP 服务。GitHub Actions（[tests.yml](../.github/workflows/tests.yml)）在推送到 `main` 和 PR 时运行菜单回放、ASan 崩溃模糊测试、固件构建和栈余量检查。构建矩阵由 `python scripts/board_registry.py` 列出，包含实验板和启用压力测试的配置。实机压力测试只在本地运行。

## 网页控制台

```sh
python tests/test_web_console.py
python tests/test_web_console.py --browser
python tests/test_web_console.py --base-url http://termtank.local/ --token TOKEN
```

默认独立启动 Host 模拟器，通过 HTTP 验证页面、配对码复用、校时与控制台开关的独立性、断线、重启保留开关与令牌、撤销配对、设置、生物投放、互动和 WebSocket 缩略帧。在同一局域网使用 `--base-url http://termtank.local/` 验证设备名解析和实际网页入口。也可填设备的 IP 地址。传入浏览器已配对的令牌后，还会检查状态、设置和实时缩略帧。模拟器的控制台地址以 `/console/` 结尾。`--browser` 使用 Playwright 核对 390 和 1280 像素宽度的配对、配对错误、断线重连和撤销配对等状态。截图保存在 `sim/build/verification/<时间>/`。Playwright 默认使用配套的 Chromium。要使用已安装的 Edge 或 Chrome，请将 `TERMTANK_CHROME_CHANNEL` 分别设为 `msedge` 或 `chrome`。

生物卡片的图案来自 `src/sys/console_specimens.png`，由模拟器调用设备的 `draw_specimen` 按 4 套主题渲染，构建时内联进网页。改动生物绘制或主题配色后重新生成，`--check` 只检查是否过期：

```sh
python scripts/generate_console_specimens.py
python scripts/generate_console_specimens.py --check
```

## 英文菜单

运行 `python tests/test_menu.py --english --geometry --board amoled_1.75c`，通过触摸菜单切换为英文，检查控件热区和文字宽度。将板型替换为 `amoled_2.16`、`lcd_1.54` 或 `lcd_3.49` 可检查其他屏幕。文字宽度检查无法识别图标遮挡或已被截断的文案，还需查看模拟器画面。

## 网络扫描

```sh
python tests/test_network_scan.py
```

Host 使用与固件相同的定长结果表，检查信号排序、同名合并、当前网络排除、空名称和 WEP 过滤，以及 16 条容量上限。

安装 Pillow 后，可用以下命令在方屏、圆屏和宽屏上回放网络流程。脚本按板型保存原始分辨率的截图，默认输出到 `sim/build/verification/`，可通过 `--output` 指定目录。

```sh
python tests/verify_network_screens.py
python tests/verify_provisioning_screens.py
```

## 浏览器操作

安装 Playwright 和 Chromium 后，运行 `python tests/test_provisioning_page.py` 检查手机配网页。在 Windows PowerShell 7 中运行 `./tests/verify-drawer.ps1` 可检查三款屏幕的抽屉手势。

## 菜单回放

```sh
python tests/test_menu.py
python tests/test_menu.py --stress-rounds 32
python tests/test_menu.py --geometry
python tests/test_menu.py --board compact_240 --geometry
```

默认每板每主题进行 8 轮连续翻页。每轮以四档输入间隔交替使用按钮、滑动或宽屏快选，双向翻遍 12 个物种，再进入档案、关闭并重新打开菜单。压力场景将鱼放到条数上限、养成熟水草，并在打开菜单前用 TT busy 生成气泡。

全路径回放覆盖所有模拟器板型的四套主题与生物菜单，包括神仙鱼解锁后立即翻到蝠鲼、各物种的标本、彩蛋说明、档案、购买和放生。Host 使用固定种子的存档夹具打开全部彩蛋物种，并覆盖老鱼放生确认。造景和系统菜单另外覆盖水草增减修剪、亮度、时钟和时区、圆屏声呐、棱镜校准、扫网、列表滚动、配网键盘、连接超时、忘记网络、控制台开关及菜单手势。网络测试使用模拟器的固定夹具，并检查网络列表在拖动时跟手且不会误选。每块板还会投放一条小银鱼，确认它立即计入缸容、从侧边游入并停在水内；再放生一条，确认它立即离开缸容统计、从最近的侧边游出后才消失。

菜单回放通过模拟器当前页面的语义 ID 操作控件。增加 `--geometry` 可检查实际导出的热区边界、重叠、尺寸分级和文字位置。AMOLED 2.16、AMOLED 1.75C 和 LCD 3.49 V2 的固定 RGB565 帧可与哈希基线独立比较。

```sh
python tests/frame_baseline.py --hashes-only --expected tests/fixtures/frame_hashes.json
```

## 随机路径崩溃模糊测试

```sh
python tests/crash_fuzz.py
python tests/crash_fuzz.py --seeds 200 --actions 5000
python tests/crash_fuzz.py --duration 30
python tests/crash_fuzz.py --asan
python tests/crash_fuzz.py --board virtual_360 --asan
```

[crash_fuzz.cpp](crash_fuzz.cpp) 与模拟器源码链接成独立程序，按种子生成确定的随机动作序列：任意位置的点按、滑动、拖拽、长按、取消的按压，不规则帧间隔，快进，合法和畸形的 TT 串口行，棱镜顶敲，棱镜、时钟和菜单切换，加点、满缸满草、彩蛋夹具、整点潜艇、换板重启、扫描完成、空扫描结果、连接途中忘记网络和控制台开关。它只判定进程是否崩溃、卡死或写坏帧缓冲两侧的哨兵区，不检查功能结果。

默认构建使用 UBSan 陷阱和 libstdc++ 边界断言，只依赖模拟器已有的编译器。`--asan` 额外启用 AddressSanitizer，需要带 ASan 运行时的编译器，如 Linux 的 g++ 或 clang，CI 使用这一档。默认并行数为 CPU 核数的四分之一，子进程以空闲优先级运行。

发现崩溃时会打印退出原因、最后若干步动作和复现命令，例如：

```sh
sim/build/crash_fuzz.exe --seed 17 --actions 3000 --trace
```

## ESP32-S3 栈余量

在已配置的 EIM ESP-IDF 环境构建目标板固件，然后检查对应的应用 ELF。

```sh
python tests/check_menu_stack.py
python tests/check_menu_stack.py --board amoled_2.16
python tests/check_menu_stack.py --build-root build/stress --board amoled_2.16
```

检查使用各板构建目录的 Xtensa 工具和 `sdkconfig`，从主任务入口计算可解析的项目栈帧最深路径。距离配置上限不足 1,024 字节、无法解析关键调用，或缺少构建产物时均返回失败。历史镜像可用 `--elf` 配合同板配置指定。

## 实机压力测试

> [!WARNING]
> 压力测试会替换板上保存的鱼缸。请使用可清空存档的测试板，将 `COMx` 换成实际串口。

先构建并烧录带压力探针的固件。`TT_STRESS` 加入 `TT:TEST` 串口命令和随机触控注入；`TT_CRASH_CHECKS` 打开栈保护、堆投毒、栈尾观察点和任务看门狗 panic。量化性能时可只开 `TT_STRESS`，避免检查本身的开销。

```sh
idf.py -B build/stress/amoled_2.16 -DTT_BOARD=amoled_2.16 -DTT_STRESS=ON -DTT_CRASH_CHECKS=ON -DSDKCONFIG=build/stress/amoled_2.16/sdkconfig build
idf.py -B build/stress/amoled_2.16 -p COMx flash
python tests/device_stress.py --port COMx --label amoled_2.16
```

脚本需要 ESP-IDF Python 环境中的 pyserial。它依次进入常态缸、满缸、满缸加时钟和声呐、最小棱镜视口、满缸开菜单、满缸忙碌投喂等场景，跳过每个场景的第一个 10 秒统计窗口后采样，最后以随机触控浸泡运行。默认每场景 40 秒，浸泡 10 分钟，可用 `--scene-seconds`、`--monkey-minutes` 和 `--seed` 调整。

串口日志和报告保存在 `build/device-stress/<时间>-<标签>/`。出现 panic、看门狗、堆损坏或重启标记，或主任务栈余量低于 1,024 字节时返回失败；慢帧比例超过 `--max-late-pct`（默认 5%）只在报告中标记。

浸泡期间固件每 60 秒最多保存一次，以免随机操作频繁写入 NVS。

### 串口命令

| 命令 | 作用 |
| --- | --- |
| `TT:TEST monkey <种子>` | 开始随机触控注入，种子为 0 时停止 |
| `TT:TEST fill <种子>` | 以种子重新生成满缸夹具，解锁全部物种并长成水草 |
| `TT:TEST prism <0\|1> [70-100]` | 关闭或开启棱镜，可附视口比例 |
| `TT:TEST clock <0\|1>`、`sonar <0\|1>`、`theme <0-3>`、`menu <0\|1>` | 切换对应设置 |
| `TT:TEST feed`、`knock`、`hour`、`busy <0\|1>` | 触发对应事件 |
| `TT:TEST stats` | 输出 `TT:STATS`，含主任务栈余量和堆最低值 |

压力构建在每条 `frame_us` 统计后也会输出一行 `TT:STATS`。
