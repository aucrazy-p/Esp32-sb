# Virtual Square 360

360 × 360 px、45 × 45 mm 为能力降级验证使用的虚拟尺寸。该板有触控，未配置 IMU、实体键与亮度调节。界面按现有 Square 家族的 480 × 480 设计画布缩放。模拟器从本目录读取板型描述，固件构建与发布包跳过该板。

```sh
python tests/test_menu.py --board virtual_360 --geometry
python tests/crash_fuzz.py --board virtual_360 --asan
```
