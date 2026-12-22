import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

from board_registry import release_boards


ROOT = Path(__file__).resolve().parents[1]
CHIP = "esp32s3"
PARTITION_TABLE_OFFSET = 0x8000
PARTITION_TABLE_SIZE = 0xC00
NVS_OFFSET = 0x9000
NVS_SIZE = 0x6000
OTA_DATA_OFFSET = 0x10000
OTA_DATA_SIZE = 0x2000
APP_OFFSET = 0x20000
APP_SIZE = 0x600000
OTA_1_OFFSET = APP_OFFSET + APP_SIZE
EFUSE_WRITERS = re.compile(
    r"^(?:esp_efuse_(?:write|burn|batch_write_commit|update_secure_version|"
    r"set_rom_log_scheme|disable_rom_download_mode|enable_rom_secure_download_mode|"
    r"set_key_)|esp_efuse_utility_burn|efuse_hal_program|esp_rom_efuse_(?:write|program))"
)
SDK_NOTICES = {
    "ESP-IDF-License.txt": "LICENSE",
    "ESP-IDF-Copyrights.rst": "docs/en/COPYRIGHT.rst",
    "ESP32-WiFi-License.txt": "components/esp_wifi/lib/LICENSE",
    "ESP32-PHY-License.txt": "components/esp_phy/lib/LICENSE",
    "FreeRTOS-License.md": "components/freertos/FreeRTOS-Kernel/LICENSE.md",
    "lwIP-License.txt": "components/lwip/lwip/COPYING",
    "wpa_supplicant-License.txt": "components/wpa_supplicant/COPYING",
    "Picolibc-License.txt": "components/esp_libc/COPYING.picolibc",
    "Newlib-License.txt": "components/esp_libc/COPYING.NEWLIB",
    "Mbed-TLS-License.txt": "components/mbedtls/mbedtls/LICENSE",
    "TF-PSA-Crypto-License.txt": "components/mbedtls/mbedtls/tf-psa-crypto/LICENSE",
}


def verify_efuse_symbols(build_dir):
    for path in (build_dir / "termtank.elf", build_dir / "bootloader/bootloader.elf"):
        symbols = subprocess.check_output(
            ["xtensa-esp32s3-elf-nm", "--defined-only", str(path)], text=True
        )
        for line in symbols.splitlines():
            fields = line.split()
            if len(fields) == 3 and fields[1] in "TtWw" and EFUSE_WRITERS.match(fields[2]):
                raise ValueError(f"{path.name} contains an eFuse writer {fields[2]}")


def verify_image(build_dir, image, board, version):
    flash = json.loads((build_dir / "flasher_args.json").read_text(encoding="utf-8"))
    files = {int(offset, 0): name for offset, name in flash["flash_files"].items()}
    offsets = {
        "bootloader": 0,
        "partition-table": PARTITION_TABLE_OFFSET,
        "otadata": OTA_DATA_OFFSET,
        "app": APP_OFFSET,
    }
    if flash["extra_esptool_args"]["chip"] != CHIP:
        raise ValueError(f"{board}: Expected an {CHIP} flash image")
    if set(files) != set(offsets.values()):
        raise ValueError(f"{board}: Unexpected flash offsets")
    for component, offset in offsets.items():
        entry = flash[component]
        if int(entry["offset"], 0) != offset or files[offset] != entry["file"]:
            raise ValueError(f"{board}: Incorrect flash entry for {component}")

    components = {offset: (build_dir / name).read_bytes() for offset, name in files.items()}
    for offset, data in components.items():
        if image[offset : offset + len(data)] != data:
            raise ValueError(f"{board}: Merged image data differs from {files[offset]} at 0x{offset:x}")

    if image[NVS_OFFSET : NVS_OFFSET + NVS_SIZE] != b"\xff" * NVS_SIZE:
        raise ValueError(f"{board}: Merged image does not contain an erased NVS partition")

    if components[OTA_DATA_OFFSET] != b"\xff" * OTA_DATA_SIZE:
        raise ValueError(f"{board}: Initial OTA data must be an erased 8 KiB image")

    app = components[APP_OFFSET]
    magic, version_bytes, name_bytes = struct.unpack_from("<I12x32s32s", app, 0x20)
    if (
        app[0] != 0xE9
        or magic != 0xABCD5432
        or version_bytes.split(b"\0", 1)[0] != version.encode("ascii")
        or name_bytes.split(b"\0", 1)[0] != b"termtank"
    ):
        raise ValueError(f"{board}: App description does not identify TermTank {version}")
    if len(app) > APP_SIZE:
        raise ValueError(f"{board}: App image exceeds the OTA slot")
    return flash["flash_settings"], components, build_dir / files[PARTITION_TABLE_OFFSET]


def verify_partition_table(idf_path, table, data):
    command = idf_path / "components/partition_table/gen_esp32part.py"
    csv = subprocess.check_output(
        [sys.executable, str(command), "--quiet", str(table)], text=True
    )
    rows = [line for line in csv.splitlines() if line and not line.startswith("#")]
    expected = [
        f"nvs,data,nvs,0x{NVS_OFFSET:x},{NVS_SIZE // 1024}K,",
        f"phy_init,data,phy,0x{NVS_OFFSET + NVS_SIZE:x},4K,",
        f"otadata,data,ota,0x{OTA_DATA_OFFSET:x},{OTA_DATA_SIZE // 1024}K,",
        f"ota_0,app,ota_0,0x{APP_OFFSET:x},{APP_SIZE // (1024 * 1024)}M,",
        f"ota_1,app,ota_1,0x{OTA_1_OFFSET:x},{APP_SIZE // (1024 * 1024)}M,",
    ]
    if rows != expected or len(data) != PARTITION_TABLE_SIZE or table.read_bytes() != data:
        raise ValueError(f"{table}: Expected the TermTank dual 6 MiB OTA layout")
    return {
        "offset": f"0x{PARTITION_TABLE_OFFSET:x}",
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "nvs": {"offset": f"0x{NVS_OFFSET:x}", "size": NVS_SIZE},
        "ota_data": {"offset": f"0x{OTA_DATA_OFFSET:x}", "size": OTA_DATA_SIZE},
        "ota_0": {"offset": f"0x{APP_OFFSET:x}", "size": APP_SIZE},
        "ota_1": {"offset": f"0x{OTA_1_OFFSET:x}", "size": APP_SIZE},
    }


def build(board, idf_path, staged, version):
    build_dir = ROOT / "build" / board
    build_dir.mkdir(parents=True, exist_ok=True)
    command = [
        sys.executable,
        str(idf_path / "tools/idf.py"),
        "-B",
        str(build_dir),
        "-D",
        f"SDKCONFIG={build_dir / 'sdkconfig'}",
        "-D",
        f"TT_BOARD={board}",
        "merge-bin",
        "-f",
        "raw",
        "-t",
        "0x0",
        "-o",
        str(staged),
    ]
    subprocess.run(command, check=True, cwd=ROOT)
    cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf-8")
    if f"TT_BOARD:STRING={board}" not in cache.splitlines():
        raise ValueError(f"{board}: Build used a different board")
    verify_efuse_symbols(build_dir)
    image = staged.read_bytes()
    settings, components, table = verify_image(build_dir, image, board, version)
    layout = verify_partition_table(idf_path, table, components[PARTITION_TABLE_OFFSET])
    description = json.loads((build_dir / "project_description.json").read_text(encoding="utf-8"))
    return settings, image, components, layout, description


def write_firmware(package, name, data, offset):
    package.writestr(name, data)
    digest = hashlib.sha256(data).hexdigest()
    print(f"{name} ({len(data)} bytes, SHA-256 {digest})")
    return {"file": name, "offset": f"0x{offset:x}", "size": len(data), "sha256": digest}


def write_notices(package, idf_path, compiler, version):
    gcc_licenses = Path(compiler).resolve().parents[1] / "share/licenses/gcc"
    sources = {name: idf_path / source for name, source in SDK_NOTICES.items()}
    sources.update(
        {
            "Waveshare-BSP-License.txt": ROOT / "src/bsp/LICENSE",
            "Espressif-mDNS-License.txt": ROOT / "managed_components/espressif__mdns/LICENSE",
            "Espressif-LCD-Touch-License.txt": ROOT / "managed_components/espressif__esp_lcd_touch/license.txt",
            "Espressif-CST816S-License.txt": ROOT / "managed_components/espressif__esp_lcd_touch_cst816s/license.txt",
            "Espressif-QRCode-License.txt": ROOT / "managed_components/espressif__qrcode/LICENSE",
            "Nayuki-QRCode-License.txt": ROOT / "scripts/third_party_notices/Nayuki-QRCode-License.txt",
            "GCC-Runtime-Exception.txt": gcc_licenses / "COPYING.RUNTIME",
            "GCC-GPL-3.0.txt": gcc_licenses / "COPYING3",
        }
    )
    for name in ("TLSF-License.txt", "FreeBSD-net80211-License.txt", "Tensilica-Xtensa-License.txt"):
        sources[name] = ROOT / "scripts/third_party_notices" / name
    for font in ("FusionPixel", "JetBrainsMono", "NotoSansCJK", "PlayfairDisplay", "Unifont"):
        name = f"OFL-{font}.txt"
        sources[f"fonts/{name}"] = ROOT / "src/render" / name
    for name, source in sorted(sources.items()):
        package.write(source, f"third_party_notices/{name}")
    package.writestr(
        "third_party_notices/THIRD-PARTY-NOTICES.txt",
        f"""TermTank {version} third-party notices

Board support code Copyright 2025-2026 Waveshare and Copyright 2021-2026
Espressif Systems (Shanghai) CO LTD, adapted for TermTank, Apache-2.0.
ESP-IDF and its Wi-Fi and PHY binary libraries are from Espressif Systems.
The component notices identify separately licensed parts of the SDK.
Espressif mDNS is Copyright 2015-2026 Espressif Systems (Shanghai) CO LTD,
Apache-2.0.
LCD-1.54 uses Espressif LCD Touch (Copyright 2015-2025 Espressif Systems
(Shanghai) CO LTD) and the CST816S driver (Copyright 2015-2026 Espressif
Systems (Shanghai) CO LTD), both under Apache-2.0.
Mbed TLS and TF-PSA-Crypto are provided under their Apache-2.0 license option.
The Xtensa GCC runtime is covered by the GCC Runtime Library Exception.
Fast PBKDF2 Copyright 2015 Joseph Birr-Pixton is under CC0 1.0.

The fonts directory contains the OFL 1.1 texts and copyright notices.
The bitmap glyphs are subsets of JetBrains Mono, Noto Sans CJK and Playfair
Display, plus Fusion Pixel on AMOLED and GNU Unifont on LCD. These glyphs
are distributed under OFL 1.1, including the OFL option for GNU Unifont.
""",
    )


def build_package(idf_path, version, selected_board, registered_boards):
    boards = registered_boards if selected_board == "all" else (selected_board,)
    output = ROOT / "build" / f"termtank_v{version}_release.zip"
    if selected_board != "all":
        output = output.parent / selected_board / f"termtank_v{version}_{selected_board}_release.zip"
    output.parent.mkdir(parents=True, exist_ok=True)
    manifest = {"version": version, "chip": CHIP, "boards": {}}
    partition_sha256 = None
    with tempfile.TemporaryDirectory(dir=output.parent) as temp_dir:
        staged = Path(temp_dir)
        with ZipFile(staged / output.name, "w", compression=ZIP_DEFLATED) as package:
            for board in boards:
                settings, image, components, layout, description = build(
                    board, idf_path, staged / f"{board}_merged.bin", version
                )
                metadata = registered_boards[board]
                if settings["flash_size"] != f"{metadata['flash_mb']}MB":
                    raise ValueError(f"{board}: Firmware flash size differs from board metadata")
                if "esp_idf" not in manifest:
                    manifest["esp_idf"] = description["git_revision"]
                    compiler = description["c_compiler"]
                if manifest["esp_idf"] != description["git_revision"] or compiler != description["c_compiler"]:
                    raise ValueError(f"{board}: Build used a different ESP-IDF or compiler")

                if partition_sha256 is None:
                    partition_sha256 = layout["sha256"]
                    ota_data = write_firmware(
                        package, f"termtank_v{version}_ota_data_initial.bin",
                        components[OTA_DATA_OFFSET], OTA_DATA_OFFSET,
                    )
                if partition_sha256 != layout["sha256"]:
                    raise ValueError(f"{board}: Partition table differs between boards")

                prefix = f"termtank_v{version}_{board}"
                install = write_firmware(package, f"{prefix}_merged.bin", image, 0)
                install["erases_nvs"] = True
                app = write_firmware(
                    package, f"{prefix}_app.bin", components[APP_OFFSET], APP_OFFSET
                )
                manifest["boards"][board] = {
                    "model": metadata["name"],
                    "flash_settings": settings,
                    "fresh_install": install,
                    "usb_update": {
                        "requires_partition_table": layout,
                        "app": app,
                        "ota_data": ota_data,
                    },
                }
            package.write(ROOT / "LICENSE", "LICENSE")
            write_notices(package, idf_path, compiler, version)
            package.writestr("manifest.json", json.dumps(manifest, indent=2) + "\n")
        (staged / output.name).replace(output)
    print(f"Release package: {output}")


def main():
    parser = argparse.ArgumentParser(
        description="Build verified TermTank images for installation and USB updates."
    )
    try:
        registered_boards = release_boards()
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    if not registered_boards:
        parser.exit(1, "No registered release boards.\n")
    parser.add_argument("--board", choices=(*registered_boards, "all"), default="all")
    args = parser.parse_args()
    idf_path = os.environ.get("IDF_PATH")
    if not idf_path:
        parser.exit(1, "Activate the ESP-IDF environment before running this script.\n")
    try:
        version = (ROOT / "config" / "version.txt").read_text(encoding="ascii").strip()
        if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version) or len(version) > 31:
            raise ValueError("config/version.txt must contain an ESP-IDF-compatible release version")
        build_package(Path(idf_path), version, args.board, registered_boards)
    except (OSError, ValueError, KeyError, struct.error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
