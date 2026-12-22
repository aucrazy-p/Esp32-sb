import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
import run


if __name__ == "__main__":
    compiler = run.find_compiler()
    output = run.SIM_DIR / "build" / ("growth.exe" if sys.platform == "win32" else "growth")
    output.parent.mkdir(exist_ok=True)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([
        compiler, "-std=gnu++20", "-O2", "-Wall", "-Wextra", "-Werror",
        f"-I{run.ROOT / 'src'}", f"-I{run.ROOT / 'include'}",
        str(run.ROOT / "tests" / "test_growth.cpp"),
        str(run.ROOT / "src" / "core" / "ecosystem.cpp"),
        str(run.ROOT / "src" / "render" / "creatures.cpp"),
        str(run.ROOT / "src" / "render" / "canvas_rgb565.cpp"),
        "-o", str(output),
    ], env=env, check=True)
    subprocess.run([str(output)], env=env, check=True)
