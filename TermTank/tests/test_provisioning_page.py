import argparse
from datetime import datetime
from pathlib import Path
import subprocess

from test_web_console import ROOT, request, sim_command, simulator, touch


def main():
    parser = argparse.ArgumentParser(description="Exercise the phone portal in Playwright.")
    parser.add_argument("--output", type=Path, default=ROOT / "sim/build/verification" /
                        datetime.now().strftime("%Y%m%d-%H%M%S"))
    options = parser.parse_args()
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with simulator() as console:
        origin = console.removesuffix("console/")
        touch(console, "aquarium.menu", "menu.tab.system", "system.network", "network.phone_setup")
        assert sim_command(console)["prov_busy"]
        assert not sim_command(console)["console_online"]
        assert b"TermTank" in request(origin, "provision/")
        credentials = {"ssid": '引号"反斜杠\\🧪', "password": "eight123"}
        request(origin, "api/prov/connect", "POST", credentials, expected=202)
        result = request(origin, "api/prov/status")
        assert result["ssid"] == credentials["ssid"]
        request(origin, "api/prov/finish?cancel=1", "POST", expected=202)
        request(origin, "api/prov/connect", "POST", b'{"ssid":"a\\u0000b","password":""}', expected=400)
        request(origin, "api/prov/connect", "POST", {"ssid": "x", "password": "x" * 64}, expected=400)
        subprocess.run(["node", ROOT / "tests/verify_provisioning.cjs", origin, output], cwd=ROOT, check=True)


if __name__ == "__main__":
    main()
