import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
import run


if __name__ == "__main__":
    compiler = run.find_compiler()
    output = run.SIM_DIR / "build" / ("network_scan.exe" if sys.platform == "win32" else "network_scan")
    output.parent.mkdir(exist_ok=True)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([
        compiler, "-std=gnu++20", "-Wall", "-Wextra", "-Werror",
        f"-I{run.ROOT / 'src'}", str(run.ROOT / "tests" / "test_network_scan.cpp"),
        "-o", str(output),
    ], env=env, check=True)
    subprocess.run([str(output)], env=env, check=True)
    print("PASS: network scan filtering, ranking, deduplication, capacity and signal bars")
