import argparse
from array import array
from contextlib import contextmanager
import ctypes
import os
from pathlib import Path
import subprocess
import tempfile
import threading

from test_menu import HostSimulator, run
from test_web_console import pair, request


ROUND_SLUG = "amoled_1.75c"
VIRTUAL_SLUG = "virtual_360"
SONAR_RIM = (451, 231, 9, 6)
CARD_SAMPLE = {
    "clock": (95, 146, 84, 4),
    "prism": (275, 146, 84, 4),
    "sonar": (95, 260, 84, 4),
    "brightness": (275, 260, 84, 4),
}
DISABLE_FEED_KEY = 1 << 0
DISABLE_SONAR = 1 << 1
DISABLE_IMU = 1 << 2
DISABLE_BRIGHTNESS = 1 << 3
DISABLED_SETTINGS = {
    "prism_enabled": True,
    "prism_mirror_h": True,
    "prism_mirror_v": False,
    "prism_viewport_scale": 85,
    "prism_brightness_level": 2,
    "brightness_level": 1,
    "smart_night": False,
    "sonar_visible": True,
}


@contextmanager
def console_server(library, save_dir):
    sim_server = run.SimServer(library, save_dir)
    with run.ThreadingHTTPServer(("127.0.0.1", 0), run.make_handler(sim_server)) as server:
        web = threading.Thread(target=server.serve_forever, daemon=True)
        idle = threading.Thread(target=sim_server.idle_loop, daemon=True)
        web.start()
        idle.start()
        try:
            yield sim_server, f"http://127.0.0.1:{server.server_port}/console/"
        finally:
            server.shutdown()
            sim_server.idle_stop.set()
            web.join()
            idle.join()


def boot(sim, sim_server, disabled=0, *, slug=ROUND_SLUG):
    board = next(board for board in sim.boards if board["slug"] == slug)
    with sim_server.lock:
        sim.lib.sim_disable_capabilities_for_test(disabled)
        sim.init(board["index"])
        if "language.zh" in sim.controls():
            sim.tap("language.zh")
        sim.lib.sim_network_event(5)
        assert sim.network().console_online
    return board


def check_menu(sim, sim_server, supported_cards=None):
    with sim_server.lock:
        sim.open_menu()
        sim.tap("menu.tab.system")
        cards = {name: array("H", sim.crop(*area)) for name, area in CARD_SAMPLE.items()}
        if supported_cards is None:
            assert all(len(set(card)) == 1 for card in cards.values()), "Expected a filled card in each System slot"
        else:
            assert cards["clock"] == supported_cards["clock"]
            for name in ("prism", "sonar", "brightness"):
                assert cards[name] != supported_cards[name], f"{name} card still visible"
            header = sim.crop(122, 24, 222, 38)
            brightness = sim.meta().brightness
            sim.tap((320, 193))
            assert sim.crop(122, 24, 222, 38) == header, "Prism calibration remained reachable"
            sim.tap((143, 308))
            sim.tap((323, 308))
            assert sim.meta().brightness == brightness
        sim.close_menu()
        assert not sim.meta().menu_open
        rim_is_visible = any(sim.crop(*SONAR_RIM))
        assert rim_is_visible == (supported_cards is None), "Sonar ring did not follow availability"
        return cards


def check_knock(sim, sim_server, supported):
    with sim_server.lock:
        assert sim.meta().prism_enabled, "Prism save did not restore before the knock check"
        values = (ctypes.c_int * 6)()
        sim.lib.sim_console_meta(values)
        before = values[4]
        sim.lib.sim_imu_tap(0.04, 0.05, 0.90)
        sim.lib.sim_console_meta(values)
        assert (values[4] > before) == supported, "Top knock did not follow runtime IMU capability"


def check_unavailable_settings(base, token):
    assert request(base, "api/status", token=token)["features"] == {
        "prism": False, "sonar": False, "brightness": False, "knock_feed": False,
    }
    before = request(base, "api/settings", token=token)
    assert not before.keys() & DISABLED_SETTINGS.keys()
    for field, value in DISABLED_SETTINGS.items():
        patch = {"theme": (before["theme"] + 1) % 4, field: value}
        request(base, "api/settings", "POST", patch, expected=409, token=token)
        assert request(base, "api/settings", token=token) == before, f"{field} patch was not atomic"


def check_virtual_square(sim, sim_server, base, browser):
    board = boot(sim, sim_server, slug=VIRTUAL_SLUG)
    with sim_server.lock:
        sim.open_menu()
        sim.tap("menu.tab.system")
        controls = sim.controls()
        assert {"system.clock", "system.network"} <= controls.keys()
        assert not any(name.startswith(("system.prism", "system.brightness", "system.knock")) for name in controls)
        sim.close_menu()
        sim.lib.sim_toggle_prism()
        assert not sim.meta().prism_enabled
        particles = (ctypes.c_int * 6)()
        sim.lib.sim_console_meta(particles)
        before = particles[4]
        sim.lib.sim_imu_tap(0.04, 0.05, 0.90)
        sim.lib.sim_console_meta(particles)
        assert particles[4] == before, "An IMU-less board responded to a top knock"
    token = pair(base)
    assert request(base, "api/status", token=token)["board"] == board["name"]
    check_unavailable_settings(base, token)
    if browser:
        script = Path(__file__).with_name("verify_feature_visibility.cjs")
        output = run.SIM_DIR / "build/verification/multi-board-stage5-360"
        env = os.environ | {"TERMTANK_FEATURE_VISIBILITY_TOKEN": token}
        subprocess.run(["node", str(script), base, str(output)], cwd=run.ROOT, env=env, check=True)
    print("PASS: virtual 360 hides unavailable controls and rejects unsupported API writes")


def main():
    parser = argparse.ArgumentParser(description="Check shared capability gates on a simulator.")
    parser.add_argument("--browser", action="store_true", help="verify real browser visibility on the virtual square")
    args = parser.parse_args()
    if run.needs_build():
        run.build_library()
    sim = HostSimulator(run.load_library())
    sim.lib.sim_disable_capabilities_for_test.argtypes = [ctypes.c_uint32]
    sim.lib.sim_disable_capabilities_for_test.restype = None
    with tempfile.TemporaryDirectory(dir=run.SIM_DIR / "build") as save_dir:
        with console_server(sim.lib, Path(save_dir)) as (sim_server, base):
            boot(sim, sim_server)
            token = pair(base)
            assert request(base, "api/status", token=token)["features"] == {
                "prism": True, "sonar": True, "brightness": True, "knock_feed": True,
            }
            assert DISABLED_SETTINGS.keys() <= request(base, "api/settings", token=token).keys()
            cards = check_menu(sim, sim_server)
            request(base, "api/settings", "POST", {"prism_enabled": True}, token=token)
            with sim_server.lock:
                assert sim.meta().prism_enabled
                sim.tick(frames=20, dt_us=125_000)

            boot(sim, sim_server)
            check_knock(sim, sim_server, supported=True)
            boot(sim, sim_server, DISABLE_IMU)
            assert not request(base, "api/status", token=token)["features"]["knock_feed"]
            check_knock(sim, sim_server, supported=False)

            boot(sim, sim_server, DISABLE_FEED_KEY | DISABLE_SONAR | DISABLE_BRIGHTNESS)
            with sim_server.lock:
                assert not sim.meta().prism_enabled, "Saved prism mode survived without a local exit"
                sim.lib.sim_toggle_prism()
                assert not sim.meta().prism_enabled, "Simulator entered prism mode without a local exit"
            check_unavailable_settings(base, token)
            check_menu(sim, sim_server, cards)
            check_virtual_square(sim, sim_server, base, args.browser)
    print("PASS: unavailable features across System controls, web settings, NVS restore and IMU input")


if __name__ == "__main__":
    main()
