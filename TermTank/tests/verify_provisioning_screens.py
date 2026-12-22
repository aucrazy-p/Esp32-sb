import argparse
from datetime import datetime
from pathlib import Path

from menu_controls import check_phone_provision
from test_menu import HostSimulator, run
from verify_network_screens import BOARDS, capture


def main():
    parser = argparse.ArgumentParser(description='Capture phone provisioning screens on the three panel shapes.')
    parser.add_argument('--output', type=Path, default=run.SIM_DIR / 'build/verification' /
                        datetime.now().strftime('%Y%m%d-%H%M%S'))
    options = parser.parse_args()
    if run.needs_build():
        run.build_library()
    sim = HostSimulator(run.load_library())
    for board in sim.boards:
        if board["slug"] not in BOARDS:
            continue

        def record(state):
            capture(sim, options.output / board["label"], state)

        check_phone_provision(sim, board["index"], record)
        print(f'{board["label"]}: phone provisioning screens captured and exit actions passed')


if __name__ == '__main__':
    main()
