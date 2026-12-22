import argparse
from array import array
import base64
from contextlib import contextmanager
from datetime import datetime
import gzip
import hashlib
from http.client import HTTPConnection, HTTPSConnection, RemoteDisconnected
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urljoin, urlsplit
from urllib.request import Request, urlopen

from menu_controls import control_point

ROOT = Path(__file__).resolve().parents[1]


@contextmanager
def simulator(save_dir=None):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    base = f"http://127.0.0.1:{port}/console/"
    command = [sys.executable, "-u", str(ROOT / "sim/run.py"), "--port", str(port)]
    if save_dir is not None:
        command += ["--save-dir", str(save_dir)]
    with subprocess.Popen(command, cwd=ROOT) as process:
        try:
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline and process.poll() is None:
                try:
                    with urlopen(base.removesuffix("console/"), timeout=1) as ready:
                        ready.read()
                        break
                except URLError:
                    time.sleep(.1)
            else:
                raise RuntimeError("simulator did not start")
            assert sim_command(base, "configure_wifi")["network_online"]
            yield base
        finally:
            process.terminate()
            process.wait(timeout=10)


def request(base, path="", method="GET", body=None, expected=200, token=None, meta=False):
    url = base + path
    headers = {}
    if isinstance(body, dict):
        body = json.dumps(body).encode()
        headers["Content-Type"] = "application/json"
    if token is not None:
        headers["Authorization"] = f"Bearer {token}"
    try:
        response = urlopen(Request(url, data=body, headers=headers, method=method), timeout=5)
    except HTTPError as error:
        response = error
    with response:
        data = response.read()
        assert response.status == expected, (url, response.status, data)
        if meta:
            return json.loads(response.headers["X-Sim-Meta"])
        if response.headers.get("Content-Encoding") == "gzip":
            data = gzip.decompress(data)
        if response.headers.get_content_type() == "application/json":
            return json.loads(data)
        return data


def check_status(base, token):
    status = request(base, "api/status", token=token)
    assert status["version"]
    assert status["board"].startswith("ESP32-S3-")
    assert 0 <= status["capacity_used"] <= status["capacity_halves"]
    assert 0 <= status["fish_count"] <= status["fish_limit"] <= 16
    assert len(status["palette"]) == 5
    if status["simulated"]:
        assert status["ssid"] == "Studio" and status["ip"] == "192.168.1.23"
        assert status["rssi"] == -50 and status["signal_bars"] == 4
    assert status["fps"] >= 0
    assert status["heap_free"] >= 0
    assert status["psram_free"] >= 0
    request(base, "api/missing", expected=404, token=token)
    request(base, "api/" + "x" * 96, expected=400, token=token)
    print(f"Console page and status verified on {status['board']}")


def sim_command(base, action=None):
    origin = base.removesuffix("console/")
    if action:
        return request(origin, "api/action", "POST", {"action": action}, meta=True)
    return request(origin, "api/tick", "POST", {}, meta=True)


def start_pairing(base):
    return request(base, "api/pair/start", "POST", {})["challenge"]


def finish_pairing(base, challenge, code, expected=200):
    return request(base, "api/pair", "POST", {"challenge": challenge, "code": f"{code:04d}"}, expected)


def pair(base):
    challenge = start_pairing(base)
    shown = sim_command(base)["pair_code"]
    assert 0 <= shown <= 9999, shown
    return finish_pairing(base, challenge, shown)["token"]


def check_pairing(base):
    assert b"TermTank" in request(base)
    request(base, "api/status", expected=401)
    request(base, "api/settings", expected=401)
    request(base, "api/settings", "POST", {"theme": 1}, expected=401)
    challenge = start_pairing(base)
    shown = sim_command(base)["pair_code"]
    assert 0 <= shown <= 9999, shown
    time.sleep(1.1)
    repeated = request(base, "api/pair/start", "POST", {})
    assert repeated["challenge"] == challenge and 0 < repeated["expires_in"] < 60
    assert sim_command(base)["pair_code"] == shown
    finish_pairing(base, challenge, (shown + 1) % 10000, expected=401)
    sim_command(base, "expire_pairing")
    finish_pairing(base, challenge, shown, expected=401)
    challenge = start_pairing(base)
    shown = sim_command(base)["pair_code"]
    assert 0 <= shown <= 9999, shown
    first = finish_pairing(base, challenge, shown)["token"]
    finish_pairing(base, challenge, shown, expected=401)
    tokens = [first] + [pair(base) for _ in range(4)]
    assert len(set(tokens)) == 5
    request(base, "api/status", expected=401, token=first)
    for token in tokens[1:]:
        request(base, "api/status", token=token)
    return tokens[-1]


def check_settings(base, token):
    before = request(base, "api/settings", token=token)
    values = {
        "language": 1,
        "utc_offset_minutes": -225,
        "theme": (before["theme"] + 1) % 4,
        "brightness_level": (before["brightness_level"] + 1) % 4,
        "prism_brightness_level": (before["prism_brightness_level"] + 1) % 3,
        "clock_enabled": not before["clock_enabled"],
        "smart_night": not before["smart_night"],
        "prism_enabled": not before["prism_enabled"],
        "prism_mirror_h": not before["prism_mirror_h"],
        "prism_mirror_v": not before["prism_mirror_v"],
        "prism_viewport_scale": 85 if before["prism_viewport_scale"] != 85 else 95,
    }
    for name, value in values.items():
        request(base, "api/settings", "POST", {name: value}, token=token)
        assert request(base, "api/settings", token=token)[name] == value, name
    for patch in ({"language": 2}, {"utc_offset_minutes": -1}, {"utc_offset_minutes": 855}):
        request(base, "api/settings", "POST", patch, expected=400, token=token)
    for scale in (65, 105, 81):
        request(base, "api/settings", "POST", {"prism_viewport_scale": scale, "theme": 0},
                expected=400, token=token)
    request(base, "api/settings", "POST", b'{"prism_enabled":', expected=400, token=token)
    assert request(base, "api/settings", token=token) == values
    return values


def touch(base, *targets):
    origin = base.removesuffix("console/")
    for target in targets:
        if isinstance(target, str):
            catalog = request(origin, "api/controls")
            controls = {item["id"]: item for item in catalog if item["visible"]}
            x, y = control_point(controls, target)
        else:
            x, y = target
        for pressed in (1, 0):
            meta = request(origin, "api/tick", "POST", {"x": x, "y": y, "pressed": pressed}, meta=True)
    return meta


def enter_system(base):
    if sim_command(base)["menu_open"]:
        assert not sim_command(base, "menu")["menu_open"]
    assert sim_command(base, "menu")["menu_open"]
    touch(base, "menu.tab.system")


def enter_console(base):
    enter_system(base)
    touch(base, "system.network", "network.console")


def require_disconnected(base, token):
    for path in ("", "api/status"):
        try:
            request(base, path, token=token)
        except (RemoteDisconnected, ConnectionError, URLError):
            continue
        raise AssertionError(f"Console still served {path or 'its page'}")


def check_switch(base, token):
    enter_system(base)
    touch(base, "system.clock")
    if not sim_command(base)["ntp_enabled"]:
        assert touch(base, "clock.time_sync")["ntp_enabled"]
    assert not touch(base, "clock.time_sync")["ntp_enabled"]
    request(base, "api/status", token=token)
    assert touch(base, "clock.time_sync")["ntp_enabled"]

    enter_console(base)
    meta = touch(base, "network.console_toggle")
    assert not meta["console_enabled"] and not meta["console_online"] and meta["network_online"]
    require_disconnected(base, token)
    deadline = time.monotonic() + 5
    while not sim_command(base)["network_synchronized"] and time.monotonic() < deadline:
        time.sleep(.05)
    assert sim_command(base)["network_synchronized"], "Console switch stopped NTP"

    meta = touch(base, "network.console_toggle")
    assert meta["console_online"]
    request(base, "api/status", token=token)
    assert not sim_command(base, "disconnect_wifi")["console_online"]
    require_disconnected(base, token)
    assert sim_command(base, "restore_wifi")["console_online"]
    request(base, "api/status", token=token)


def check_clear_pairing(base, token):
    enter_console(base)
    touch(base, "network.console_clear", "network.cancel")
    request(base, "api/status", token=token)
    touch(base, "network.console_clear", "network.confirm")
    request(base, "api/status", expected=401, token=token)


def check_creatures(base, token):
    def species():
        return request(base, "api/creatures", token=token)["species"]

    def change(path, expected=200, body=None):
        return request(base, "api/" + path, "POST", {} if body is None else body, expected, token)

    request(base, "api/creatures", expected=401)
    locked = species()[2]
    assert not locked["unlocked"] and locked["unlock_cost"] == 25
    unlock = f"creatures/{locked['id']}/unlock"
    result = change(f"creatures/{locked['id']}/add", expected=409)
    assert result["error"] == locked["reason"] == "物种尚未解锁"

    count = sim_command(base)["fish_count"]
    assert sim_command(base, "menu")["menu_open"]
    blocked = sim_command(base)
    for path in ("feed", "tap", "creatures/0/add", "creatures/0/release", unlock):
        assert change(path, expected=409)["error"] == "请返回鱼缸画面"
    unchanged = sim_command(base)
    assert unchanged["fish_count"] == count and unchanged["food_count"] == blocked["food_count"]
    assert not sim_command(base, "menu")["menu_open"]
    egg = next(fish for fish in species() if fish["unknown"])
    assert egg["hint"] and egg["unlock_cost"] == 0
    points = request(base, "api/creatures", token=token)["points"]
    assert change(unlock, expected=409)["error"] == "点数不足"
    assert change(f"creatures/{egg['id']}/unlock", expected=409)["error"] == "达成条件后自动解锁"
    assert request(base, "api/creatures", token=token)["points"] == points
    sim_command(base, "points")
    balance = request(base, "api/creatures", token=token)["points"]
    change(unlock)
    change(unlock)
    result = request(base, "api/creatures", token=token)
    assert result["points"] == balance - locked["unlock_cost"]
    assert result["species"][locked["id"]]["unlocked"]
    assert sim_command(base)["fish_count"] == count
    change(f"creatures/{locked['id']}/add")
    assert sim_command(base)["fish_count"] == count + 1

    before_feed = sim_command(base)["food_count"]
    change("feed")
    assert sim_command(base)["food_count"] > before_feed
    before_ripple = sim_command(base)["ripple_count"]
    change("tap")
    assert sim_command(base)["ripple_count"] > before_ripple

    for fish in species():
        for _ in range(fish["count"]):
            change(f"creatures/{fish['id']}/release", body={"confirm": True})
    change("creatures/0/release")
    assert sim_command(base)["fish_count"] == 0
    for _ in range(16):
        change("creatures/0/add")
    capped = request(base, "api/status", token=token)
    assert capped["fish_count"] == 16 and capped["capacity_used"] < capped["capacity_halves"]
    assert change("creatures/0/add", expected=409)["error"] == "鱼缸已满"
    for _ in range(16):
        change("creatures/0/release")

    sim_command(base, "menu_fixture")
    for _ in range(6):
        change("creatures/3/add")
    full = request(base, "api/status", token=token)
    assert full["capacity_used"] == full["capacity_halves"] == 24 and full["fish_count"] == 6
    assert change("creatures/0/add", expected=409)["error"] == "空间不够放小银鱼"
    change("creatures/3/release")
    sim_command(base, "points")
    before = request(base, "api/status", token=token)["points"]
    puffer = species()[7]
    assert puffer["unlocked"] and puffer["cost"] == 40
    change("creatures/7/add")
    assert request(base, "api/status", token=token)["points"] == before - puffer["cost"]
    sim_command(base, "menu_fixture")
    assert change("creatures/7/release", expected=409)["confirm"]
    change("creatures/7/release", body={"confirm": True})
    assert request(base, "api/status", token=token)["points"] == before - puffer["cost"]
    print("Stock restrictions, points, release confirmation, feeding and tapping verified")


PREVIEW_FRAME_BYTES = 240 * 240 * 2
PREVIEW_PAYLOAD_BYTES = PREVIEW_FRAME_BYTES + 2 * (240 * 240 // 32768 + 2)


def decode_preview(payload):
    pixels = array("H")
    read = 0
    while read < len(payload):
        token, = struct.unpack_from("<H", payload, read)
        read += 2
        count = (token & 0x7FFF) + 1
        if token & 0x8000:
            pixels.extend([struct.unpack_from("<H", payload, read)[0]] * count)
            read += 2
        else:
            pixels.frombytes(payload[read:read + 2 * count])
            read += 2 * count
    assert read == len(payload) and len(pixels) * 2 == PREVIEW_FRAME_BYTES, (read, len(payload), len(pixels))
    return pixels
WEBSOCKET_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


@contextmanager
def websocket(base, token, expected=101):
    url = urlsplit(urljoin(base, "api/preview"))
    connection_type = HTTPSConnection if url.scheme == "https" else HTTPConnection
    connection = connection_type(url.hostname, url.port, timeout=5)
    key = base64.b64encode(os.urandom(16)).decode("ascii")
    headers = {
        "Connection": "Upgrade",
        "Upgrade": "websocket",
        "Sec-WebSocket-Key": key,
        "Sec-WebSocket-Version": "13",
        "Sec-WebSocket-Protocol": "termtank" if token is None else f"termtank, bearer.{token}",
    }
    try:
        connection.request("GET", url.path, headers=headers)
        with connection.getresponse() as response:
            assert response.status == expected, (url.path, response.status, expected)
            if expected == 101:
                accept = base64.b64encode(hashlib.sha1((key + WEBSOCKET_GUID).encode("ascii")).digest()).decode()
                assert response.getheader("Sec-WebSocket-Accept") == accept
                assert response.getheader("Sec-WebSocket-Protocol") == "termtank"
            yield connection.sock, response.fp
    finally:
        connection.close()


def recv_frame(stream, opcode):
    header = stream.read(2)
    assert len(header) == 2, header
    flags, size = header
    assert flags == 0x80 | opcode and size < 128, (flags, size)
    if size == 126:
        size, = struct.unpack("!H", stream.read(2))
    elif size == 127:
        size, = struct.unpack("!Q", stream.read(8))
    assert size <= PREVIEW_PAYLOAD_BYTES, size
    data = stream.read(size)
    assert len(data) == size, (len(data), size)
    return data


def recv_preview(stream):
    meta = json.loads(recv_frame(stream, 1))
    payload = recv_frame(stream, 2)
    decode_preview(payload)
    assert len(payload) < PREVIEW_FRAME_BYTES // 4, f"Preview compressed only to {len(payload)} bytes"
    width, height = meta["display"]
    x, y, w, h = meta["viewport"]
    assert 0 <= x < width and 0 < w <= width - x, meta
    assert 0 <= y < height and 0 < h <= height - y, meta
    assert len(meta["mirror"]) == 2 and all(isinstance(flag, bool) for flag in meta["mirror"]), meta
    return meta


def close_preview(sock, stream):
    payload = struct.pack("!H", 1000)
    mask = os.urandom(4)
    masked = bytes(value ^ mask[i] for i, value in enumerate(payload))
    sock.sendall(bytes((0x88, 0x80 | len(payload))) + mask + masked)
    while True:
        lead = stream.peek(1)
        if not lead:
            return
        opcode = lead[0] & 0xf
        recv_frame(stream, opcode)
        if opcode == 8:
            return


def check_preview(base, token, sim_meta=None):
    with websocket(base, None, expected=401):
        pass
    with websocket(base, token) as first:
        meta = recv_preview(first[1])
        assert recv_preview(first[1])["seq"] > meta["seq"]
        close_preview(*first)
    if sim_meta is not None:
        time.sleep(0.1)
        stopped = sim_meta()["preview_frames"]
        assert stopped > 0
        time.sleep(0.75)
        assert sim_meta()["preview_frames"] == stopped, "preview capture continued without subscribers"


def check_simulator():
    with tempfile.TemporaryDirectory(prefix="console-") as temp:
        save_dir = Path(temp)
        with simulator(save_dir) as base:
            touch(base, "language.zh")
            token = check_pairing(base)
            check_status(base, token)
            values = check_settings(base, token)
            deadline = time.monotonic() + 8
            while not list(save_dir.rglob("aquarium_v6")):
                if time.monotonic() >= deadline:
                    raise RuntimeError("the simulator did not save the aquarium")
                time.sleep(.05)

        with simulator(save_dir) as base:
            assert request(base, "api/settings", token=token) == values
            check_creatures(base, token)
            check_preview(base, token, lambda: sim_command(base))
            check_switch(base, token)
            touch(base, "network.console_toggle")
            require_disconnected(base, token)

        with simulator(save_dir) as base:
            meta = sim_command(base)
            assert meta["network_online"] and not meta["console_enabled"]
            require_disconnected(base, token)
            enter_console(base)
            touch(base, "network.console_toggle")
            request(base, "api/status", token=token)
            check_clear_pairing(base, token)
    print("Pairing, independent NTP, console stop/restart, retained tokens and revocation verified")


def main():
    parser = argparse.ArgumentParser(description="TermTank web console HTTP tests")
    parser.add_argument("--browser", action="store_true", help="also drive Chromium at 390 and 1280 pixels")
    parser.add_argument("--output", type=Path, help="Playwright screenshot directory")
    parser.add_argument("--token", help="token from a previously paired browser")
    parser.add_argument("--base-url", help="console URL for a running device or simulator")
    args = parser.parse_args()
    if args.base_url:
        base = args.base_url.rstrip("/") + "/"
        assert b"TermTank" in request(base)
        request(base, "api/status", expected=401)
        if args.token:
            check_status(base, args.token)
            check_settings(base, args.token)
            check_preview(base, args.token)
        else:
            print("Page and 401 verified. Supply --token for authenticated settings tests.")
    else:
        check_simulator()
        if args.browser:
            with simulator() as base:
                output = args.output or ROOT / "sim/build/verification" / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
                script = ROOT / "tests/drive-console.cjs"
                subprocess.run(["node", str(script), base, str(output)], check=True, cwd=ROOT)
                print(f"Screenshots: {output}")


if __name__ == "__main__":
    main()
