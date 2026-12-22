# Virtual Compact Square 240

240 × 240 px、27.72 × 27.72 mm 和外设能力取自 [Waveshare 1.54 硬件核对](../../waveshare/lcd_1.54/hardware.md)。使用 CompactSquare 界面和造景参数。屏上键盘由按键物理尺寸停用，手机配网使用独立扫码页。模拟器从本目录读取板型描述，固件构建与发布包跳过该板。

```sh
python tests/test_menu.py --board compact_240 --geometry
python tests/crash_fuzz.py --board compact_240 --asan
```
