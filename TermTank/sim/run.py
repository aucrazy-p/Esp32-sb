#!/usr/bin/env python3

import argparse
import ctypes
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

from console_preview import configure_preview, serve_preview

ROOT = Path(__file__).resolve().parents[1]
SIM_DIR = ROOT / "sim"
sys.path.insert(0, str(ROOT / "scripts"))

import console_page  # noqa: E402
LIB_EXT = ".dll" if sys.platform == "win32" else ".dylib" if sys.platform == "darwin" else ".so"
LIB_PATH = SIM_DIR / "build" / f"libtermtank_sim{LIB_EXT}"
INDEX_PATH = SIM_DIR / "index.html"
CONSOLE_PATH = ROOT / "src" / "sys" / "console.html"
PROVISION_PATH = ROOT / "src" / "sys" / "provision.html"
SPECIMEN_SHEET_PATH = ROOT / "src" / "sys" / "console_specimens.png"
VERSION = ROOT / "config" / "version.txt"
SIM_VERSION_DEFINE = '-DTT_SIM_VERSION="' + VERSION.read_text(encoding="utf-8").strip() + '"'

BOARD_REGISTRY = SIM_DIR / "build" / "board_registry.generated.h"
LEGACY_BOARD_ORDER = {"amoled_2.16": 0, "amoled_1.75c": 1, "lcd_3.49": 2}

CPP_SOURCES = [
    SIM_DIR / "sim_bridge.cpp",
    SIM_DIR / "nvs_file.cpp",
    ROOT / "src" / "app" / "app_frame.cpp",
    ROOT / "src" / "sys" / "storage_nvs.cpp",
    ROOT / "src" / "sys" / "web_console.cpp",
    ROOT / "src" / "sys" / "web_console_preview.cpp",
    ROOT / "src" / "core" / "ecosystem.cpp",
    ROOT / "src" / "render" / "canvas_rgb565.cpp",
    ROOT / "src" / "render" / "aquarium.cpp",
    ROOT / "src" / "render" / "creatures.cpp",
    ROOT / "src" / "render" / "holo" / "Scene.cpp",
    ROOT / "src" / "render" / "holo" / "SceneArt.cpp",
    ROOT / "src" / "render" / "holo" / "ArtData.cpp",
    ROOT / "src" / "render" / "holo" / "ChristmasAudio.cpp",
    ROOT / "src" / "render" / "holo" / "ChristmasMusic.cpp",
    ROOT / "src" / "sys" / "usb_companion.cpp",
    ROOT / "src" / "sys" / "provisioning.cpp",
    ROOT / "src" / "sys" / "provisioning_api.cpp",
    ROOT / "src" / "sys" / "provisioning_session.cpp",
    ROOT / "src" / "ui" / "touch_menu.cpp",
    ROOT / "src" / "ui" / "network_editor.cpp",
    ROOT / "src" / "ui" / "phone_provisioning.cpp",
]

WATCH_PATTERNS = [
    SIM_DIR / "run.py",
    SIM_DIR / "nvs_file.cpp",
    VERSION,
    SIM_DIR / "sim_bridge.cpp",
    SIM_DIR / "control_api.h",
    *sorted((SIM_DIR / "stubs").glob("*.h")),
    *sorted((ROOT / "include").glob("*.h")),
    *sorted((ROOT / "src").rglob("*.h")),
    *sorted((ROOT / "src").rglob("*.cpp")),
]


def prepare_board_registry():
    headers = sorted((ROOT / "boards").glob("*/*/board.h"))
    headers.sort(key=lambda path: LEGACY_BOARD_ORDER.get(path.parent.name, len(LEGACY_BOARD_ORDER)))
    if not headers:
        raise FileNotFoundError("No board definitions found under boards/")

    includes = []
    entries = []
    ids = set()
    for header in headers:
        slug = header.parent.name
        if not re.fullmatch(r"[a-z][a-z0-9_.-]*", slug):
            raise ValueError(f"Invalid board directory name: {slug}")
        identifier = re.sub(r"[^a-z0-9_]", "_", slug)
        if identifier in ids:
            raise ValueError(f"Duplicate C++ identifier for board {slug}: {identifier}")
        ids.add(identifier)
        includes.append(f'#include "{header.relative_to(ROOT).as_posix()}"')
        entries.append(f'    Entry{{"{slug}", &tt::boards::{identifier}::profile}},')

    source = "\n".join([
        "#pragma once",
        "",
        "#include <array>",
        "",
        *includes,
        "",
        "namespace tt::sim_boards {",
        "",
        "struct Entry {",
        "    const char* slug;",
        "    const BoardProfile* profile;",
        "};",
        "",
        "inline constexpr std::array entries{",
        *entries,
        "};",
        "",
        "}",
        "",
    ]).encode("utf-8")
    BOARD_REGISTRY.parent.mkdir(parents=True, exist_ok=True)
    if not BOARD_REGISTRY.exists() or BOARD_REGISTRY.read_bytes() != source:
        descriptor, temporary = tempfile.mkstemp(prefix="board-registry-", dir=BOARD_REGISTRY.parent)
        try:
            with os.fdopen(descriptor, "wb") as output:
                output.write(source)
            os.replace(temporary, BOARD_REGISTRY)
        finally:
            Path(temporary).unlink(missing_ok=True)
    return (*headers, BOARD_REGISTRY)


def build_inputs():
    return (*WATCH_PATTERNS, *prepare_board_registry())


def board_include_flags():
    prepare_board_registry()
    return (f"-I{ROOT}", f"-I{BOARD_REGISTRY.parent}")


class SimBoardInfo(ctypes.Structure):
    _fields_ = [
        ("slug", ctypes.c_char_p),
        ("model_name", ctypes.c_char_p),
        ("display_name", ctypes.c_char_p),
        ("vendor", ctypes.c_char_p),
        ("width", ctypes.c_int32),
        ("height", ctypes.c_int32),
        ("shape", ctypes.c_int32),
        ("layout", ctypes.c_int32),
        ("width_mm", ctypes.c_float),
        ("height_mm", ctypes.c_float),
        ("capacity_halves", ctypes.c_int32),
        ("battery_supported", ctypes.c_int32),
    ]


class SimControlShape(ctypes.Structure):
    _fields_ = [(name, ctypes.c_int32) for name in ("x", "y", "w", "h", "radius")]

    def to_dict(self):
        return {name: getattr(self, name) for name, _ in self._fields_}


class SimControl(ctypes.Structure):
    _fields_ = [
        ("id", ctypes.c_char * 96),
        ("label", ctypes.c_char * 128),
        ("draw", SimControlShape),
        ("hit", SimControlShape),
        ("clip", SimControlShape),
        ("clipped", ctypes.c_int32),
        ("visible", ctypes.c_int32),
        ("enabled", ctypes.c_int32),
        ("landmark", ctypes.c_int32),
    ]

    def to_dict(self):
        return {
            "id": self.id.decode("utf-8", errors="replace"),
            "label": self.label.decode("utf-8", errors="replace"),
            "draw": self.draw.to_dict(),
            "hit": self.hit.to_dict(),
            "clip": self.clip.to_dict() if self.clipped else None,
            "visible": bool(self.visible),
            "enabled": bool(self.enabled),
            "landmark": bool(self.landmark),
        }


def control_catalog(lib, measure_text=False):
    out = (SimControl * (128 if measure_text else 64))()
    count = lib.sim_controls(out, len(out), measure_text)
    if count > len(out):
        out = (SimControl * count)()
        count = lib.sim_controls(out, len(out), measure_text)
    return [control.to_dict() for control in out[:count]]


def board_catalog(lib):
    result = []
    for index in range(lib.sim_board_count()):
        board = SimBoardInfo()
        if not lib.sim_board_info(index, ctypes.byref(board)):
            raise RuntimeError(f"Could not read simulator board {index}")
        result.append({
            "index": index,
            "slug": board.slug.decode("utf-8"),
            "name": board.model_name.decode("utf-8"),
            "label": board.display_name.decode("utf-8"),
            "vendor": board.vendor.decode("utf-8"),
            "width": board.width,
            "height": board.height,
            "shape": board.shape,
            "layout": board.layout,
            "width_mm": round(board.width_mm, 3),
            "height_mm": round(board.height_mm, 3),
            "capacity_halves": board.capacity_halves,
            "battery_supported": bool(board.battery_supported),
        })
    return result


class SimMeta(ctypes.Structure):
    _fields_ = [
        ("width", ctypes.c_int32),
        ("height", ctypes.c_int32),
        ("shape", ctypes.c_int32),
        ("board_type", ctypes.c_int32),
        ("fish_count", ctypes.c_int32),
        ("fish_cap", ctypes.c_int32),
        ("weed_count", ctypes.c_int32),
        ("weed_max_pct", ctypes.c_int32),
        ("points", ctypes.c_uint32),
        ("menu_open", ctypes.c_int32),
        ("prism_enabled", ctypes.c_int32),
        ("clock_enabled", ctypes.c_int32),
        ("brightness", ctypes.c_int32),
        ("theme", ctypes.c_int32),
        ("hot_x", ctypes.c_int32),
        ("hot_y", ctypes.c_int32),
        ("hot_w", ctypes.c_int32),
        ("hot_h", ctypes.c_int32),
    ]

    def to_dict(self):
        return {name: getattr(self, name) for name, _ in self._fields_}


class SimNetworkMeta(ctypes.Structure):
    _fields_ = [
        ("page", ctypes.c_int32),
        ("status", ctypes.c_int32),
        ("scan", ctypes.c_int32),
        ("access_points", ctypes.c_int32),
        ("online", ctypes.c_int32),
        ("ntp", ctypes.c_int32),
        ("synchronized", ctypes.c_int32),
        ("console_enabled", ctypes.c_int32),
        ("console_online", ctypes.c_int32),
        ("paired", ctypes.c_int32),
        ("ssid", ctypes.c_char * 33),
    ]


def network_meta(lib):
    meta = SimNetworkMeta()
    lib.sim_network_meta(ctypes.byref(meta))
    return meta


def needs_build(force=False):
    if force or not LIB_PATH.exists():
        return True
    lib_mtime = LIB_PATH.stat().st_mtime
    return any(p.exists() and p.stat().st_mtime > lib_mtime for p in build_inputs())


def find_compiler():
    candidates = ["clang++", "g++"]
    if sys.platform == "win32":
        candidates.extend([
            r"C:\msys64\ucrt64\bin\g++.exe",
            r"C:\msys64\ucrt64\bin\clang++.exe",
            r"C:\msys64\mingw64\bin\g++.exe",
            r"C:\msys64\clang64\bin\clang++.exe",
        ])
    for candidate in candidates:
        found = shutil.which(candidate) if not Path(candidate).is_absolute() else (candidate if Path(candidate).exists() else None)
        if found:
            return found
    raise FileNotFoundError("No host C++20 compiler (clang++ or g++) found")


def build_library():
    LIB_PATH.parent.mkdir(parents=True, exist_ok=True)
    compiler = find_compiler()
    cmd = [
        compiler,
        "-std=gnu++20",
        SIM_VERSION_DEFINE,
        "-O2",
        "-ffp-contract=off",
        "-Wall",
        "-Wextra",
        "-shared",
    ]
    if sys.platform == "win32":
        cmd.extend([
            "-D_POSIX_THREAD_SAFE_FUNCTIONS",
            "-static-libgcc",
            "-static-libstdc++",
        ])
    else:
        cmd.append("-fPIC")
    cmd.extend([
        f"-I{SIM_DIR / 'stubs'}",
        f"-I{ROOT / 'src'}",
        f"-I{ROOT / 'include'}",
        *board_include_flags(),
        *[str(src) for src in CPP_SOURCES],
        "-o",
        str(LIB_PATH),
    ])
    if sys.platform == "win32":
        cmd.extend(["-Wl,-Bstatic", "-lwinpthread", "-Wl,-Bdynamic"])
    print(f"Building host simulator library with {compiler}...", flush=True)
    env = os.environ.copy()
    compiler_dir = str(Path(compiler).parent)
    env["PATH"] = compiler_dir + os.pathsep + env.get("PATH", "")
    subprocess.run(cmd, check=True, env=env)
    print(f"Built {LIB_PATH}", flush=True)


def load_library():
    if sys.platform == "win32":
        compiler_dir = Path(find_compiler()).parent
        if compiler_dir.exists() and hasattr(os, "add_dll_directory"):
            os.add_dll_directory(str(compiler_dir))
    lib = ctypes.CDLL(str(LIB_PATH))
    lib.sim_console_request.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t,
                                        ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t]
    lib.sim_console_request.restype = ctypes.c_int
    lib.sim_provision_request.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t,
                                         ctypes.c_char_p, ctypes.c_size_t]
    lib.sim_provision_request.restype = ctypes.c_int
    lib.sim_provision_event.argtypes = [ctypes.c_int]
    lib.sim_provision_event.restype = None
    lib.sim_provision_meta.argtypes = [ctypes.POINTER(ctypes.c_int)]
    lib.sim_provision_meta.restype = None
    lib.sim_console_available.argtypes = []
    lib.sim_console_available.restype = ctypes.c_bool
    lib.sim_network_meta.argtypes = [ctypes.POINTER(SimNetworkMeta)]
    lib.sim_network_meta.restype = None
    lib.sim_network_event.argtypes = [ctypes.c_int]
    lib.sim_network_event.restype = None
    lib.sim_console_meta.argtypes = [ctypes.POINTER(ctypes.c_int)]
    lib.sim_console_meta.restype = None
    lib.sim_console_expire_pairing.argtypes = []
    lib.sim_console_expire_pairing.restype = None
    lib.sim_configure_storage.argtypes = [ctypes.c_char_p]
    lib.sim_configure_storage.restype = None
    lib.sim_board_count.argtypes = []
    lib.sim_board_count.restype = ctypes.c_int
    lib.sim_board_info.argtypes = [ctypes.c_int, ctypes.POINTER(SimBoardInfo)]
    lib.sim_board_info.restype = ctypes.c_bool
    lib.sim_controls.argtypes = [ctypes.POINTER(SimControl), ctypes.c_int, ctypes.c_bool]
    lib.sim_controls.restype = ctypes.c_int
    lib.sim_init.argtypes = [ctypes.c_int]
    lib.sim_reset.argtypes = []
    lib.sim_step.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    lib.sim_usb_companion.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
    lib.sim_usb_companion.restype = None
    lib.sim_framebuffer.restype = ctypes.POINTER(ctypes.c_uint16)
    lib.sim_get_meta.argtypes = [ctypes.POINTER(SimMeta)]
    lib.sim_imu_tap.argtypes = [ctypes.c_float, ctypes.c_float, ctypes.c_float]
    lib.sim_imu_tap.restype = None
    lib.sim_add_points.argtypes = [ctypes.c_uint32]
    lib.sim_grow_weeds.argtypes = []
    lib.sim_menu_fixture.argtypes = []
    lib.sim_cycle_battery.argtypes = []
    lib.sim_cycle_battery.restype = None
    lib.sim_toggle_menu.argtypes = []
    lib.sim_toggle_clock.argtypes = []
    lib.sim_toggle_prism.argtypes = []
    lib.sim_toggle_scene.argtypes = []
    lib.sim_christmas_burst.argtypes = [ctypes.c_int]
    lib.sim_christmas_knock.argtypes = [ctypes.c_int]
    lib.sim_announce_hour.argtypes = []
    lib.sim_fast_forward.argtypes = [ctypes.c_int]
    configure_preview(lib)
    return lib


def provision_meta(lib):
    values = (ctypes.c_int * 4)()
    lib.sim_provision_meta(values)
    return dict(zip(("prov_state", "prov_reason", "prov_phones", "prov_busy"), values))


def provision_request(lib, method, path, body=b""):
    output = ctypes.create_string_buffer(8192)
    status = lib.sim_provision_request(method.encode(), path.encode(), body, len(body), output, len(output))
    return status, output.value


class SimServer:
    def __init__(self, lib, save_dir=None):
        self.lib = lib
        self.boards = board_catalog(lib)
        self.lock = threading.Lock()
        self.active_client = ""
        self.last_tick = 0.0
        self.idle_stop = threading.Event()
        self.lib.sim_configure_storage(str(save_dir).encode("utf-8") if save_dir is not None else b"")
        self.lib.sim_init(0)

    def idle_loop(self):
        while not self.idle_stop.wait(.02):
            with self.lock:
                if time.monotonic() - self.last_tick > .08:
                    self.lib.sim_step(20_000, 0, -1, -1)

    def frame_payload(self):
        meta = SimMeta()
        self.lib.sim_get_meta(ctypes.byref(meta))
        nbytes = meta.width * meta.height * 2
        ptr = self.lib.sim_framebuffer()
        raw = ctypes.string_at(ptr, nbytes)
        console_keys = ("pair_code", "prism_mirror_h", "prism_mirror_v", "prism_viewport_scale",
                        "food_count", "ripple_count")
        console = (ctypes.c_int * len(console_keys))()
        self.lib.sim_console_meta(console)
        console_meta = dict(zip(console_keys, console))
        console_meta["preview_frames"] = self.lib.sim_console_preview_count()
        net = network_meta(self.lib)
        console_meta |= {"network_online": bool(net.online), "ntp_enabled": bool(net.ntp),
                         "network_synchronized": bool(net.synchronized),
                         "network_ssid": net.ssid.decode("utf-8", errors="replace"),
                         "console_enabled": bool(net.console_enabled), "console_online": bool(net.console_online)}
        return meta.to_dict() | console_meta | provision_meta(self.lib), raw

    def activate_client(self, client):
        if client != self.active_client:
            self.lib.sim_step(1000, 2, -1, -1)
            self.active_client = client

    def tick(self, dt_us, pressed, x, y, client):
        with self.lock:
            if client != self.active_client:
                if pressed != 1:
                    return self.frame_payload()
                self.activate_client(client)
            self.last_tick = time.monotonic()
            self.lib.sim_step(int(dt_us), int(pressed), int(x), int(y))
            return self.frame_payload()

    def set_board(self, board, client):
        with self.lock:
            self.active_client = client
            self.lib.sim_init(int(board))
            return self.frame_payload()

    def usb_companion(self, line, client):
        with self.lock:
            self.activate_client(client)
            if isinstance(line, str):
                data = (line + "\n").encode("utf-8", errors="surrogatepass")
                self.lib.sim_usb_companion(data, len(data))
            return self.frame_payload()

    def action(self, name, client):
        with self.lock:
            self.activate_client(client)
            if name == "reset":
                self.lib.sim_reset()
            elif name == "imu_tap":
                self.lib.sim_imu_tap(0.04, 0.05, 0.90)
            elif name == "points":
                self.lib.sim_add_points(50)
            elif name == "grow_weeds":
                self.lib.sim_grow_weeds()
            elif name == "battery":
                self.lib.sim_cycle_battery()
            elif name == "menu":
                self.lib.sim_toggle_menu()
            elif name == "clock":
                self.lib.sim_toggle_clock()
            elif name == "prism":
                self.lib.sim_toggle_prism()
            elif name == "scene":
                self.lib.sim_toggle_scene()
            elif name == "xmas_knock":
                self.lib.sim_christmas_knock(1)
            elif name == "xmas_pause":
                self.lib.sim_christmas_knock(3)
            elif name == "xmas_volume":
                self.lib.sim_christmas_knock(4)
            elif name == "hour":
                self.lib.sim_announce_hour()
            elif name == "menu_fixture":
                self.lib.sim_menu_fixture()
            elif name == "configure_wifi":
                self.lib.sim_network_event(5)
            elif name == "disconnect_wifi":
                self.lib.sim_network_event(2)
                self.lib.sim_step(20000, 0, -1, -1)
            elif name == "restore_wifi":
                self.lib.sim_network_event(3)
                self.lib.sim_network_event(5)
            elif name == "toggle_console":
                self.lib.sim_network_event(6)
            elif name in ("phone_join", "phone_leave", "phone_idle_timeout", "phone_limit_success"):
                events = {"phone_join": 1, "phone_leave": 2, "phone_idle_timeout": 3, "phone_limit_success": 4}
                self.lib.sim_provision_event(events[name])
                self.lib.sim_step(20000, 0, -1, -1)
            elif name == "expire_pairing":
                self.lib.sim_console_expire_pairing()
            elif name == "ff":
                self.lib.sim_fast_forward(300)
            return self.frame_payload()


def make_handler(sim_server):
    class Handler(BaseHTTPRequestHandler):
        def console_unavailable(self):
            if sim_server.lib.sim_console_available():
                return False
            self.close_connection = True
            return True

        protocol_version = "HTTP/1.1"
        disable_nagle_algorithm = True

        def log_message(self, format, *args):
            return

        def read_json(self):
            length = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(length) if length > 0 else b"{}"
            return json.loads(body.decode("utf-8") or "{}")

        def send_frame(self, meta, raw):
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(raw)))
            self.send_header("X-Sim-Meta", json.dumps(meta))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            self.wfile.write(raw)

        def send_file(self, path, content_type):
            if not path.exists():
                self.send_error(404)
                return
            self.send_bytes(path.read_bytes(), content_type)

        def send_bytes(self, data, content_type):
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            self.wfile.write(data)

        def console_api(self):
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = -1
            if not 0 <= length <= 512:
                self.close_connection = True
                self.send_error(400)
                return
            body = self.rfile.read(length)
            token = self.headers.get("Authorization", "").removeprefix("Bearer ")
            output = ctypes.create_string_buffer(4096)
            status = sim_server.lib.sim_console_request(self.command.encode(), self.path[8:].encode(), body,
                                                        len(body), token.encode(), output, len(output))
            data = output.value
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def provision_api(self, path):
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = -1
            if not 0 <= length <= 640:
                self.close_connection = True
                self.send_error(400)
                return
            body = self.rfile.read(length) if length else b""
            with sim_server.lock:
                status, data = provision_request(sim_server.lib, self.command, path, body)
            if status == 200 and path == "/":
                self.send_file(PROVISION_PATH, "text/html; charset=utf-8")
                return
            self.send_response(status)
            if status == 303:
                self.send_header("Location", "/provision/")
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            if self.path.startswith("/api/prov/"):
                self.provision_api(self.path)
                return
            if self.path.startswith("/provision/"):
                self.provision_api(self.path[len("/provision"):])
                return
            if self.path.startswith("/console/") and self.console_unavailable():
                return
            if self.path in ("/", "/index.html"):
                self.send_file(INDEX_PATH, "text/html; charset=utf-8")
            elif self.path == "/api/boards":
                self.send_bytes(json.dumps(sim_server.boards).encode("utf-8"), "application/json; charset=utf-8")
            elif self.path == "/api/controls":
                with sim_server.lock:
                    controls = control_catalog(sim_server.lib)
                self.send_bytes(json.dumps(controls).encode("utf-8"), "application/json; charset=utf-8")
            elif self.path == "/console/":
                self.send_bytes(console_page.render(CONSOLE_PATH, SPECIMEN_SHEET_PATH), "text/html; charset=utf-8")
            elif self.path == "/console/api/preview":
                serve_preview(self, sim_server.lib)
            elif self.path.startswith("/console/api/"):
                self.console_api()
            else:
                self.send_error(404)

        def do_POST(self):
            if self.path.startswith("/api/prov/"):
                self.provision_api(self.path)
                return
            if self.path.startswith("/console/api/"):
                if not self.console_unavailable():
                    self.console_api()
                return
            data = self.read_json()
            client = self.headers.get("X-Sim-Client", "")
            if self.path == "/api/tick":
                meta, raw = sim_server.tick(
                    data.get("dt_us", 20000),
                    data.get("pressed", 0),
                    data.get("x", -1),
                    data.get("y", -1),
                    client,
                )
                self.send_frame(meta, raw)
            elif self.path == "/api/board":
                meta, raw = sim_server.set_board(data.get("board", 0), client)
                self.send_frame(meta, raw)
            elif self.path == "/api/action":
                meta, raw = sim_server.action(data.get("action", ""), client)
                self.send_frame(meta, raw)
            elif self.path == "/api/tt":
                meta, raw = sim_server.usb_companion(data.get("line", ""), client)
                self.send_frame(meta, raw)
            else:
                self.send_error(404)

    return Handler


def main():
    parser = argparse.ArgumentParser(description="TermTank C++ firmware host simulator")
    parser.add_argument("--save-dir", type=Path, help="persist each board through the simulator NVS directory")
    parser.add_argument("--port", type=int, default=18766)
    parser.add_argument("--rebuild", action="store_true")
    args = parser.parse_args()

    if needs_build(args.rebuild):
        build_library()

    lib = load_library()
    sim_server = SimServer(lib, args.save_dir)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(sim_server))
    print(f"TermTank Host Simulator running at http://127.0.0.1:{args.port}/", flush=True)
    idle = threading.Thread(target=sim_server.idle_loop, daemon=True)
    idle.start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        sim_server.idle_stop.set()
        idle.join()


if __name__ == "__main__":
    sys.exit(main())
