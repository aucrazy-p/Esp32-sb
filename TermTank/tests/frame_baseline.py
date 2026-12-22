import argparse
from array import array
import ctypes
from hashlib import sha256
import json
from pathlib import Path
import sys

from menu_controls import (
    BAD_PASSWORD, CLEAR_PAIRING, CONNECTING, CONSOLE, FORGET, KEYBOARD, LIST, PHONE,
    SCANNING, SCAN_READY, WELCOME, check_phone_provision, choose_cafe, type_keys,
)
from test_menu import ANGELFISH, SILVERFISH, SPECIES_COUNT, THEME_COUNT, HostSimulator, move, run, selection


SEED = 2945 * 1440 + 11 * 60 + 23
FILL_SEED = 7109
PROVISION_STARTING = 1
LEGACY_SLUGS = ("amoled_2.16", "amoled_1.75c", "lcd_3.49")


class BaselineSimulator(HostSimulator):
    def __init__(self, lib):
        super().__init__(lib)
        self.theme = 0
        self.lib.sim_configure_storage(b"")
        for name, parameter, result in (
            ("sim_set_seed", ctypes.c_uint32, None),
            ("sim_fill_tank", ctypes.c_uint32, None),
            ("sim_release_fish", ctypes.c_int, ctypes.c_int),
            ("sim_stock_fish", ctypes.c_int, ctypes.c_int),
        ):
            function = getattr(self.lib, name)
            function.argtypes = [parameter]
            function.restype = result
        self.lib.sim_start_pairing.argtypes = []
        self.lib.sim_start_pairing.restype = ctypes.c_int
        self.lib.sim_set_seed(SEED)

    def init(self, board):
        super().init(board)
        self.open_menu()
        self.tap("menu.tab.scape")
        self.tap(f"scape.theme.{self.theme}")
        assert self.meta().theme == self.theme
        self.close_menu()

    def console_meta(self):
        values = (ctypes.c_int * 6)()
        self.lib.sim_console_meta(values)
        return values


def capture_tank(sim, board, capture):
    sim.init(board)
    sim.open_menu()
    sim.tap("menu.tab.scape")
    for _ in range(sim.meta().weed_count):
        sim.tap("scape.weed.remove")
    sim.close_menu()
    for species in range(SPECIES_COUNT):
        while sim.lib.sim_release_fish(species):
            pass
    sim.lib.sim_fast_forward(8)
    assert sim.meta().fish_count == sim.meta().weed_count == 0
    capture("tank-empty")

    sim.init(board)
    tank = sim.meta()
    half_count = tank.fish_cap // 2
    angelfish = half_count // 2
    sim.lib.sim_menu_fixture()
    for _ in range(angelfish):
        assert sim.lib.sim_stock_fish(ANGELFISH) == 0
    for _ in range(half_count - tank.fish_count - angelfish):
        assert sim.lib.sim_stock_fish(SILVERFISH) == 0
    sim.open_menu()
    sim.tap("menu.tab.scape")
    for _ in range(tank.weed_count // 2):
        sim.tap("scape.weed.remove")
    sim.close_menu()
    sim.lib.sim_fast_forward(8)
    assert sim.meta().fish_count == half_count
    assert sim.meta().weed_count == tank.weed_count - tank.weed_count // 2
    capture("tank-half")

    sim.lib.sim_fill_tank(FILL_SEED)
    assert sim.lib.sim_stock_fish(SILVERFISH) != 0
    sim.tick()
    capture("tank-full")

    sim.open_menu()
    sim.tap("menu.tab.system")
    sim.tap("system.clock")
    capture("clock-unknown")
    assert sim.meta().brightness == 65, "Automatic brightness must stay at 65% before time is set"
    digits = sim.region("clock.digits")
    unknown = sim.crop(*digits)
    sim.tap("clock.minute_up")
    assert sim.crop(*digits) != unknown, "Minute adjustment did not set the clock"
    capture("clock-manual")
    sim.lib.sim_toggle_menu()
    sim.lib.sim_toggle_clock()
    sim.tick(frames=20)
    assert sim.meta().clock_enabled
    capture("desktop-clock")
    sim.lib.sim_toggle_clock()

    sim.open_menu()
    sim.tap("menu.tab.system")
    sim.tap("system.clock")
    smart_night = "clock.smart_night" in sim.controls()
    for _ in range(12):
        sim.tap("clock.hour_up")
    sim.lib.sim_toggle_menu()
    sim.tick(frames=20)
    capture("tank-night")
    if smart_night:
        assert sim.meta().brightness == 65, "Late-night fade should start at daytime brightness"
        sim.tick(frames=240, dt_us=125_000)
        assert 39 <= sim.meta().brightness <= 41, "Unexpected brightness halfway through the late-night fade"
        sim.tick(frames=240, dt_us=125_000)
        assert sim.meta().brightness == 15, "Late-night fade did not reach 15% after one minute"
    else:
        assert sim.meta().brightness == 30, "Automatic LCD night brightness should be 30%"


def capture_prism(sim, board, capture):
    sim.init(board)
    horizontal, vertical = "prism.mirror_h", "prism.mirror_v"
    for name, change, expected in (
        ("normal", vertical, (0, 0)),
        ("horizontal", horizontal, (1, 0)),
        ("both", vertical, (1, 1)),
        ("vertical", horizontal, (0, 1)),
    ):
        sim.open_menu()
        sim.tap("menu.tab.system")
        sim.tap("system.prism")
        sim.tap(change)
        assert tuple(sim.console_meta()[1:3]) == expected
        capture(f"prism-calibration-{name}")
        sim.lib.sim_toggle_menu()
        sim.lib.sim_toggle_prism()
        sim.tick(frames=26, dt_us=100_000)
        assert sim.meta().prism_enabled
        capture(f"prism-tank-{name}")
        sim.lib.sim_toggle_prism()
        sim.tick(frames=26, dt_us=100_000)


def capture_menu(sim, board, capture):
    sim.init(board)
    sim.open_menu()
    sim.tap("menu.tab.scape")
    capture("scape-and-themes")
    sim.tap("menu.tab.system")
    capture("system")
    sim.tap("menu.tab.biology")
    labels = set()
    for species in range(SPECIES_COUNT):
        labels.add(selection(sim, species, set()))
        capture(f"biology-species-{species:02d}")
        move(sim, species, 1, gesture=False)
    assert len(labels) == SPECIES_COUNT, "Species selection skipped a page"

    sim.lib.sim_menu_fixture()
    header = sim.crop(*sim.region("menu.header"))
    sim.tap("biology.specimen")
    assert sim.crop(*sim.region("menu.header")) != header, "Specimen did not open its archive"
    capture("biology-archive")
    sim.tap("menu.back")
    assert sim.crop(*sim.region("menu.header")) == header
    residents = sim.meta().fish_count
    x, y = sim.point("biology.release")
    release = (x - 12, y - 9, 24, 18)
    resting = sim.crop(*release)
    sim.tap("biology.release")
    assert sim.meta().fish_count == residents and sim.crop(*release) != resting
    capture("biology-release-confirmation")
    sim.tap("biology.add")
    assert sim.meta().fish_count == residents + 1
    capture("biology-after-stock")


def capture_network(sim, board, capture):
    sim.init(board)
    settle = lambda: sim.tick(frames=7, dt_us=125_000)
    sim.open_menu()
    sim.tap("menu.tab.system")
    sim.tap("system.network")
    assert sim.network().page == LIST and sim.network().scan == SCANNING
    capture("network-scanning")
    settle()
    assert sim.network().scan == SCAN_READY and sim.network().access_points == 16
    capture("network-list")
    sim.lib.sim_network_event(1)
    settle()
    assert sim.network().scan == SCAN_READY and not sim.network().access_points
    capture("network-no-results")
    sim.lib.sim_network_event(0)
    settle()

    sim.tap("network.manual")
    assert sim.network().page == KEYBOARD
    keys = set()
    for page in range(1, 6):
        key = next(name for name in sim.controls() if name.startswith("keyboard.key."))
        x, y = sim.point(key)
        first_key = (x - 7, y - 9, 14, 18)
        resting = sim.crop(*first_key)
        keys.add(resting)
        capture(f"keyboard-{page}")
        if page == 1:
            sim.touch(1, (x, y))
            assert sim.crop(*first_key) != resting, "Keyboard press did not redraw its key"
            capture("keyboard-pressed")
            sim.touch(2, (x, y))
            sim.tick()
        sim.tap("keyboard.next")
    assert len(keys) == 5, "Keyboard selection skipped a page"

    sim.tap("keyboard.back")
    sim.tap("network.row.2")
    assert sim.network().page == KEYBOARD
    type_keys(sim, "bbbbbbbb")
    sim.tap("keyboard.connect")
    assert sim.network().status == CONNECTING
    capture("network-connecting")
    settle()
    assert sim.network().status == BAD_PASSWORD and sim.network().page == KEYBOARD
    capture("keyboard-password-error")
    sim.tap("keyboard.back")
    choose_cafe(sim)
    assert sim.network().status == CONNECTING
    settle()
    assert sim.network().page == WELCOME and sim.network().ssid == b"Cafe_Guest"
    capture("network-welcome")
    sim.tap("network.confirm")
    assert sim.network().page == LIST and sim.network().online
    capture("network-online")

    sim.tap("network.forget")
    assert sim.network().page == FORGET
    capture("network-forget-confirmation")
    sim.tap("network.cancel")
    sim.tap("network.console")
    assert sim.network().page == CONSOLE
    capture("console-menu")
    sim.tap("network.console_toggle")
    assert not sim.network().console_online
    capture("console-disabled")
    sim.tap("network.console_clear")
    assert sim.network().page == CLEAR_PAIRING
    capture("console-clear-confirmation")
    sim.tap("network.cancel")
    sim.tap("network.console_toggle")
    assert sim.network().console_online
    sim.tap("network.back")
    sim.tap("network.back")
    sim.close_menu()
    assert not sim.meta().menu_open and not sim.network().ntp
    assert sim.lib.sim_start_pairing() == 200
    assert 0 <= sim.console_meta()[0] <= 9999
    capture("console-pairing-code")


def capture_phone_starting(sim, board, capture):
    sim.init(board)
    sim.open_menu()
    sim.tap("menu.tab.system")
    sim.tap("system.network")
    sim.tick(frames=7, dt_us=125_000)
    sim.tap("network.phone_setup")
    assert sim.network().page == PHONE and run.provision_meta(sim.lib)["prov_state"] == PROVISION_STARTING
    capture("phone-starting")


def capture_board(sim, board, output, hashes_only):
    if not hashes_only:
        from PIL import Image

    board_frames = {}
    meta = sim.meta()
    width, height = meta.width, meta.height
    for theme in range(THEME_COUNT):
        sim.theme = theme
        frames = {}
        board_frames[str(theme)] = frames
        folder = output / sim.board()["label"] / f"theme-{theme}"
        if not hashes_only:
            folder.mkdir(parents=True, exist_ok=True)

        def capture(name):
            assert name not in frames
            assert sim.meta().theme == theme
            frame = sim.crop(0, 0, width, height)
            if sys.byteorder != "little":
                pixels = array("H", frame)
                pixels.byteswap()
                frame = pixels.tobytes()
            frames[name] = sha256(frame).hexdigest()
            if not hashes_only:
                image = Image.frombytes("RGB", (width, height), frame, "raw", "BGR;16")
                image.save(folder / f"{name}.png")

        capture_tank(sim, board, capture)
        capture_prism(sim, board, capture)
        capture_menu(sim, board, capture)
        capture_network(sim, board, capture)
        check_phone_provision(sim, board, lambda state: capture(f"phone-{state}"))
        capture_phone_starting(sim, board, capture)
    return {"width": width, "height": height, "themes": board_frames}


def compare_hashes(expected, actual):
    equal = True
    for board in sorted(expected.keys() | actual.keys()):
        left, right = expected.get(board, {}), actual.get(board, {})
        if (left.get("width"), left.get("height")) != (right.get("width"), right.get("height")):
            print(f"{board}: framebuffer dimensions changed")
            equal = False
        left_themes, right_themes = left.get("themes", {}), right.get("themes", {})
        for theme in sorted(left_themes.keys() | right_themes.keys()):
            left_frames, right_frames = left_themes.get(theme, {}), right_themes.get(theme, {})
            for frame in sorted(left_frames.keys() | right_frames.keys()):
                if left_frames.get(frame) != right_frames.get(frame):
                    print(f"{board}/{theme}/{frame}: {left_frames.get(frame, 'missing')} -> "
                          f"{right_frames.get(frame, 'missing')}")
                    equal = False
    return equal


def main():
    parser = argparse.ArgumentParser(description="Capture deterministic TermTank RGB565 regression frames.")
    parser.add_argument("--output", type=Path, default=run.SIM_DIR / "build/verification/frame-baseline")
    parser.add_argument("--expected", type=Path, help="fail when any RGB565 frame SHA-256 differs")
    parser.add_argument("--hashes-only", action="store_true", help="skip PNG encoding and the Pillow dependency")
    args = parser.parse_args()
    expected = json.loads(args.expected.read_bytes()) if args.expected is not None else None
    if run.needs_build():
        run.build_library()
    sim = BaselineSimulator(run.load_library())
    manifest = {}
    registered = {board["slug"]: board for board in sim.boards}
    for slug in LEGACY_SLUGS:
        board = registered[slug]
        sim.init(board["index"])
        name = board["label"]
        entry = capture_board(sim, board["index"], args.output, args.hashes_only)
        manifest[name] = entry
        print(f"{name}: {sum(len(frames) for frames in entry['themes'].values())} frames", flush=True)

    args.output.mkdir(parents=True, exist_ok=True)
    report = args.output / "hashes.json"
    report.write_bytes((json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode("utf-8"))
    print(report)
    if expected is not None:
        if not compare_hashes(expected, manifest):
            return 1
        print(f"All frame hashes match {args.expected}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
