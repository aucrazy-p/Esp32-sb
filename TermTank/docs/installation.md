# TermTank 固件安装与升级

当前版本通过 USB 安装和升级。以下示例使用 v1.0.0 的 `amoled_2.16` 固件和 Windows PowerShell。

1. 对照[开发板列表](../README.md#有开发板)确认型号和固件标识。从[发布页](https://github.com/eMUQI/TermTank/releases/latest)下载并解压 `termtank_v<版本号>_release.zip`。
2. 用 USB 数据线连接开发板，关闭占用串口的程序。在解压目录打开 PowerShell，将命令中的 `COMx` 换成实际串口，文件名换成对应版本和板型的文件名。
3. 使用 esptool 5.x。尚未安装时运行 `python -m pip install "esptool>=5,<6"`。
4. 打开 `manifest.json`，在 `boards` 中找到对应固件标识。写入前用 `Get-FileHash 文件名 -Algorithm SHA256` 核对每个镜像的摘要和清单中的 `sha256`，并确认写入地址与 `offset` 一致。

> [!WARNING]
> 已有鱼缸并希望保留进度时，请直接跳到[保留存档升级](#保留存档升级)。整包写入会清空鱼缸存档和已保存的 Wi-Fi 配置。

## 首次安装或清空重装

将 `fresh_install.file` 指定的 `*_merged.bin` 写入 `0x0`。

```powershell
python -m esptool --chip esp32s3 --port COMx write-flash 0x0 termtank_v1.0.0_amoled_2.16_merged.bin
```

## 保留存档升级

适用于已有 TermTank 固件的同款开发板。升级前请关闭整片擦除，先读取当前分区表并核对 SHA-256。

```powershell
python -m esptool --chip esp32s3 --port COMx read-flash 0x8000 0xc00 current-partitions.bin
if ($LASTEXITCODE -ne 0) { throw "读取分区表失败" }
Get-FileHash current-partitions.bin -Algorithm SHA256
```

将摘要与清单中对应板型的 `usb_update.requires_partition_table.sha256` 比较。**如果不匹配，请停止写入，先核对设备现有分区布局。**

确认匹配后，将 `usb_update.ota_data.file` 写入 `0x10000`，将 `usb_update.app.file` 写入 `0x20000`。

```powershell
python -m esptool --chip esp32s3 --port COMx write-flash 0x10000 termtank_v1.0.0_ota_data_initial.bin 0x20000 termtank_v1.0.0_amoled_2.16_app.bin
```

## 分区布局

发布包中的四款开发板统一使用双 6 MiB 应用槽分区表，包含 `nvs`（`0x9000`，24 KiB）、`phy_init`（`0xf000`，4 KiB）、`otadata`（`0x10000`，8 KiB）、`ota_0`（`0x20000`，6 MiB）和 `ota_1`（`0x620000`，6 MiB）。双槽为后续 OTA 更新与自动回滚预留分区基础。
