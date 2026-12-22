import argparse
from array import array
from datetime import datetime
from pathlib import Path

from menu_controls import check_console_controls, check_network
from test_menu import HostSimulator, run


BOARDS = ('amoled_2.16', 'amoled_1.75c', 'lcd_3.49')


def capture(sim, folder, state):
    from PIL import Image

    meta = sim.meta()
    pixels = array("H", sim.crop(0, 0, meta.width, meta.height))
    rgb = bytearray(3 * len(pixels))
    rgb[0::3] = bytes(((v >> 11) * 255 // 31) for v in pixels)
    rgb[1::3] = bytes(((v >> 5 & 63) * 255 // 63) for v in pixels)
    rgb[2::3] = bytes(((v & 31) * 255 // 31) for v in pixels)
    actual = Image.frombytes("RGB", (meta.width, meta.height), bytes(rgb))
    folder.mkdir(parents=True, exist_ok=True)
    actual.save(folder / f"state-{state}.png")


def main():
    parser = argparse.ArgumentParser(description="Replay device network paths and capture native framebuffer images.")
    parser.add_argument("--output", type=Path, default=run.SIM_DIR / "build/verification" /
                        datetime.now().strftime("%Y%m%d-%H%M%S"))
    options = parser.parse_args()
    if run.needs_build():
        run.build_library()
    sim = HostSimulator(run.load_library())
    sim.lib.sim_set_seed(1296)
    for board in sim.boards:
        if board["slug"] not in BOARDS:
            continue
        index, name = board["index"], board["label"]
        folder = options.output / name

        def record(state):
            capture(sim, folder, state)

        check_network(sim, index, record)
        check_console_controls(sim, index, record)
        print(f"{name}: captured network and console screens in {folder}")


if __name__ == "__main__":
    main()
