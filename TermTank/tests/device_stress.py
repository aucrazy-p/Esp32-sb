import argparse
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path
import queue
import re
import sys
import threading
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial is required; run inside the ESP-IDF Python environment")

ROOT = Path(__file__).resolve().parents[1]
FRAME = re.compile(r"frame_us samples=(\d+) interval=(\d+) logic=(\d+) draw=(\d+) present=(\d+) late30=(\d+) "
                   r"p95_ms<=(\d+) p99_ms<=(\d+) max_us=(\d+) fish=(\d+) weeds=(\d+) particles=(\d+)")
STATS = re.compile(r"TT:STATS uptime_s=(\d+) stack_free=(\d+) heap_internal_free=(\d+) heap_internal_min=(\d+) "
                   r"heap_psram_free=(\d+) heap_psram_min=(\d+)")
CRASH_MARKERS = (
    "Guru Meditation", "abort() was called", "Stack canary watchpoint", "stack overflow", "Backtrace:",
    "CORRUPT HEAP", "Task watchdog got triggered", "assert failed", "rst:0x", "Rebooting...",
)
MINIMUM_STACK_BYTES = 1024
FRAME_WINDOW_S = 10

SCENES = {
    "baseline": ["menu 0", "prism 0", "clock 0", "busy 0"],
    "full": ["fill 7"],
    "full-clock-sonar": ["clock 1", "sonar 1"],
    "full-prism-min": ["prism 1 70"],
    "full-menu": ["prism 0", "menu 1"],
    "full-busy-feed": ["menu 0", "busy 1", "feed"],
}
REPEATING = {"full-busy-feed": ["feed", "knock"]}


@dataclass
class SceneResult:
    name: str
    frames: list = field(default_factory=list)
    stats: list = field(default_factory=list)

    def summary(self):
        if not self.frames:
            return None
        samples = sum(f[0] for f in self.frames)
        weighted = lambda i: sum(f[0] * f[i] for f in self.frames) / samples
        return {
            "fps": 1e6 / weighted(1),
            "logic": weighted(2),
            "draw": weighted(3),
            "present": weighted(4),
            "late_pct": 100 * sum(f[5] for f in self.frames) / samples,
            "p99_ms": max(f[7] for f in self.frames),
            "max_ms": max(f[8] for f in self.frames) / 1000,
            "fish": self.frames[-1][9],
            "particles": max(f[11] for f in self.frames),
            "stack_free": min((s[1] for s in self.stats), default=None),
            "heap_min": min((s[3] for s in self.stats), default=None),
        }


class Device:
    def __init__(self, port, log_path):
        self.port = serial.Serial()
        self.port.port = port
        self.port.baudrate = 115200
        self.port.timeout = 0.2
        self.port.dtr = False
        self.port.rts = False
        self.port.open()
        self.lines = queue.Queue()
        self.crashes = []
        self.log = log_path.open("w", encoding="utf-8")
        self.running = True
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        pending = b""
        while self.running:
            try:
                pending += self.port.read(4096)
            except serial.SerialException as error:
                self.crashes.append(f"serial port lost: {error}")
                return
            *complete, pending = pending.split(b"\n")
            for raw in complete:
                line = raw.decode(errors="replace").rstrip("\r")
                self.log.write(f"{time.monotonic():.3f} {line}\n")
                if any(marker in line for marker in CRASH_MARKERS):
                    self.crashes.append(line)
                self.lines.put(line)
            self.log.flush()

    def send(self, command):
        self.port.write(f"TT:TEST {command}\n".encode())
        self.port.flush()

    def drain(self):
        while not self.lines.empty():
            self.lines.get_nowait()

    def wait_for(self, prefix, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                line = self.lines.get(timeout=0.2)
            except queue.Empty:
                continue
            if prefix in line:
                return line
        return None

    def close(self):
        self.running = False
        time.sleep(0.3)
        self.port.close()
        self.log.close()


def command(device, text):
    device.send(text)
    if not device.wait_for(f"TT:TEST ok {text}", 3):
        raise RuntimeError(f"device did not acknowledge '{text}'")


def collect(device, result, seconds, repeat=()):
    device.drain()
    deadline = time.monotonic() + seconds
    next_repeat = time.monotonic()
    while time.monotonic() < deadline and not device.crashes:
        if repeat and time.monotonic() >= next_repeat:
            for text in repeat:
                device.send(text)
            next_repeat = time.monotonic() + 2
        try:
            line = device.lines.get(timeout=0.2)
        except queue.Empty:
            continue
        if match := FRAME.search(line):
            result.frames.append(tuple(int(v) for v in match.groups()))
        elif match := STATS.search(line):
            result.stats.append(tuple(int(v) for v in match.groups()))


def run_scene(device, name, commands, seconds, repeat=()):
    print(f"[{name}] {', '.join(commands) or 'no setup'}", flush=True)
    for text in commands:
        command(device, text)
    warmup = SceneResult(name)
    collect(device, warmup, FRAME_WINDOW_S + 1, repeat)
    result = SceneResult(name)
    collect(device, result, seconds, repeat)
    return result


def format_table(results, label):
    rows = [f"## {label}", "",
            "| 场景 | FPS | logic µs | draw µs | present µs | late30 % | p99 ms | max ms | 鱼 | 粒子峰值 | 栈余量 B | 内部堆最低 B |",
            "|---|---|---|---|---|---|---|---|---|---|---|---|"]
    for result in results:
        s = result.summary()
        if not s:
            rows.append(f"| {result.name} | 无帧数据 |||||||||||")
            continue
        rows.append(f"| {result.name} | {s['fps']:.1f} | {s['logic']:.0f} | {s['draw']:.0f} | {s['present']:.0f} | "
                    f"{s['late_pct']:.1f} | {s['p99_ms']} | {s['max_ms']:.1f} | {s['fish']} | {s['particles']} | "
                    f"{s['stack_free'] if s['stack_free'] is not None else '-'} | "
                    f"{s['heap_min'] if s['heap_min'] is not None else '-'} |")
    return "\n".join(rows)


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description="TermTank on-device crash and performance stress run")
    parser.add_argument("--port", required=True, help="serial port of a board running a TT_STRESS firmware")
    parser.add_argument("--label", default="", help="name for the report, e.g. amoled_2.16")
    parser.add_argument("--scene-seconds", type=int, default=40, help="measured seconds per scene after warm-up")
    parser.add_argument("--monkey-minutes", type=float, default=10, help="random touch soak length; 0 skips it")
    parser.add_argument("--seed", type=int, default=1, help="random touch seed")
    parser.add_argument("--scenes", nargs="*", choices=list(SCENES), default=list(SCENES))
    parser.add_argument("--max-late-pct", type=float, default=5.0, help="late30 share that marks a scene as slow")
    args = parser.parse_args()

    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    out = ROOT / "build" / "device-stress" / f"{stamp}-{args.label or args.port.replace('/', '_')}"
    out.mkdir(parents=True, exist_ok=True)
    device = Device(args.port, out / "serial.log")
    print(f"Serial log: {out / 'serial.log'}")
    print("The run replaces the aquarium saved on this board.", flush=True)
    results = []
    failures = []
    try:
        device.send("stats")
        if not device.wait_for("TT:STATS", 5):
            raise RuntimeError("no TT:STATS reply; flash a firmware built with -DTT_STRESS=ON")
        command(device, "monkey 0")
        for name in args.scenes:
            results.append(run_scene(device, name, SCENES[name], args.scene_seconds, REPEATING.get(name, ())))
            if device.crashes:
                break
        if args.monkey_minutes > 0 and not device.crashes:
            for text in ("busy 0", "menu 0", "prism 0", "fill 11", f"monkey {args.seed}"):
                command(device, text)
            print(f"[monkey] seed {args.seed}, {args.monkey_minutes:g} min", flush=True)
            soak = SceneResult(f"monkey-{args.seed}")
            collect(device, soak, args.monkey_minutes * 60)
            results.append(soak)
            if not device.crashes:
                command(device, "monkey 0")
    except RuntimeError as error:
        failures.append(str(error))
    finally:
        device.close()

    failures += [f"crash marker: {line}" for line in device.crashes]
    slow = []
    for result in results:
        s = result.summary()
        if s is None:
            continue
        if s["stack_free"] is not None and s["stack_free"] < MINIMUM_STACK_BYTES:
            failures.append(f"{result.name}: main task stack free {s['stack_free']} B < {MINIMUM_STACK_BYTES} B")
        if s["late_pct"] > args.max_late_pct:
            slow.append(f"{result.name}: late30 {s['late_pct']:.1f}% > {args.max_late_pct}%")

    report = format_table(results, args.label or args.port)
    verdict = ["", "### 结论", ""] + ([f"- 失败：{f}" for f in failures] or ["- 无崩溃，栈余量达标"]) + \
              [f"- 慢帧：{s}" for s in slow]
    text = report + "\n" + "\n".join(verdict) + "\n"
    (out / "report.md").write_text(text, encoding="utf-8")
    print("\n" + text)
    print(f"Report: {out / 'report.md'}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
