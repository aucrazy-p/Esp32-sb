import argparse
from array import array
import ctypes
from pathlib import Path
import sys
import tempfile

from menu_controls import control_point, label_ink, open_tab, run_control_paths

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
import run


THEME_COUNT = 4
SILVERFISH, ANGELFISH, MANTA_RAY, SUBMARINE = 0, 2, 3, 9
EGGS = (7, 8, SUBMARINE)
COSTS = (0, 0, 25, 50, 35, 45, 60, 40, 40, 80, 35, 45)
SPECIES_COUNT = len(COSTS)
PALETTE_ACCENT = ((0, 245, 212), (57, 255, 20), (72, 202, 228), (255, 183, 3))


class HostSimulator:
    def __init__(self, lib, geometry=None, english=False):
        self.english = english
        self.lib = lib
        self.geometry = geometry
        self.boards = run.board_catalog(lib)
        self.lib.sim_menu_fixture.argtypes = []
        self.lib.sim_menu_fixture.restype = None

    def init(self, board):
        self.lib.sim_init(board)
        if self.english:
            self.open_menu()
            self.tap("menu.tab.system")
            self.tap("system.language")
            self.tap("language.en")
            if "menu.tab.biology" in self.controls():
                self.tap("menu.tab.biology")
            else:
                self.tap("menu.back")
            self.close_menu()

    def meta(self):
        meta = run.SimMeta()
        self.lib.sim_get_meta(ctypes.byref(meta))
        return meta

    def network(self):
        return run.network_meta(self.lib)

    def board(self):
        return self.boards[self.meta().board_type]

    def controls(self):
        catalog = run.control_catalog(self.lib, measure_text=self.geometry is not None)
        if self.geometry is not None:
            self.geometry.check(self.board(), catalog)
        items = [item for item in catalog if item["visible"] and item["id"] != "layout.text"]
        result = {item["id"]: item for item in items}
        assert len(items) == len(result), "Duplicate visible control ID"
        return result

    def region(self, target):
        item = self.controls().get(target)
        assert item is not None, f"Missing visible region {target}"
        return tuple(item["draw"][key] for key in ("x", "y", "w", "h"))

    def point(self, target, *, allow_disabled=False):
        return control_point(self.controls(), target, allow_disabled=allow_disabled)

    def touch(self, pressed, point, dt_us=20_000):
        self.lib.sim_step(dt_us, pressed, *point)

    def tap(self, target, dt_us=20_000, *, allow_disabled=False):
        point = self.point(target, allow_disabled=allow_disabled) if isinstance(target, str) else target
        self.touch(1, point, dt_us)
        self.touch(0, point, dt_us)

    def swipe(self, start, end, dt_us=20_000):
        self.touch(1, start, dt_us)
        self.touch(1, end, dt_us)
        self.touch(0, end, dt_us)

    def tick(self, frames=1, dt_us=20_000):
        for _ in range(frames):
            self.touch(0, (-1, -1), dt_us)

    def crop(self, x, y, w, h):
        meta = self.meta()
        assert 0 <= x < x + w <= meta.width and 0 <= y < y + h <= meta.height
        start = ctypes.addressof(self.lib.sim_framebuffer().contents)
        return b"".join(ctypes.string_at(start + 2 * (row * meta.width + x), 2 * w)
                        for row in range(y, y + h))

    def open_menu(self):
        self.tap("aquarium.menu")
        assert self.meta().menu_open == 1, "Menu did not open from the touch hotspot"

    def close_menu(self):
        self.tap("menu.close")
        assert self.meta().menu_open == 0, "Menu did not close from its control"

    def add_points(self, points):
        self.lib.sim_add_points(points)


def open_biology(sim):
    sim.open_menu()
    if "biology.specimen" not in sim.controls():
        open_tab(sim, "biology")


def swipe_drawer(sim, direction, dt_us=20_000):
    x, y, w, h = sim.region("menu.drawer")
    center_x, center_y = x + w // 2, y + h // 2
    offset = w // 7
    sim.swipe((center_x + direction * offset, center_y),
              (center_x - direction * offset, center_y), dt_us)


def move(sim, current, direction, gesture, dt_us=20_000):
    selected = (current + direction) % SPECIES_COUNT
    if gesture:
        swipe_drawer(sim, direction, dt_us)
    else:
        controls = sim.controls()
        if "biology.group_next" in controls:
            slots = sum(name.startswith("biology.slot.") for name in controls)
            assert slots
            groups = (SPECIES_COUNT + slots - 1) // slots
            steps = (selected // slots - current // slots) % groups
            for _ in range(steps):
                sim.tap("biology.group_next", dt_us)
            sim.tap(f"biology.slot.{selected % slots}", dt_us)
        else:
            sim.tap("biology.next" if direction > 0 else "biology.previous", dt_us)
    return selected


def selection(sim, species, revealed):
    controls = sim.controls()
    regions = ["biology.name"]
    if species in EGGS and species not in revealed:
        regions.extend(("biology.index", "biology.lore"))
    crops = [sim.crop(*sim.region(region)) for region in regions if region in controls]
    assert crops, "Missing biology text landmarks"
    return b"".join(crops)


def check_selection(sim, species, revealed, reference):
    assert sim.meta().menu_open == 1
    assert selection(sim, species, revealed) == reference[species], (
        sim.board()["label"], sim.meta().theme, "incorrect species or unresponsive menu", species
    )


def archive_index(sim):
    r, g, b = PALETTE_ACCENT[sim.meta().theme]
    ink = ((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)
    mask = bytes(pixel == ink for pixel in array("H", sim.crop(*sim.region("archive.page_index"))))
    assert any(mask), "Archive page index was not drawn"
    return mask


def archive(sim, multiple=False):
    close = sim.region("menu.close")
    navigation = close if close[1] >= sim.meta().height // 2 else sim.region("menu.header")
    nested = "menu.back" in sim.controls()
    opened_region = sim.region("biology.specimen") if nested else navigation
    returned_region = sim.region("biology.name") if nested else navigation
    opened_ink = label_ink(sim, opened_region)
    biology_ink = label_ink(sim, returned_region)
    sim.tap("biology.specimen")
    current = sim.controls()
    assert "menu.back" in current and "biology.specimen" not in current and label_ink(sim, opened_region) != opened_ink, (
        "Specimen did not open its archive"
    )
    if multiple:
        first = archive_index(sim)
        sim.tap("archive.next")
        second = archive_index(sim)
        assert first != second, "Next archive control did not select another resident"
        swipe_drawer(sim, -1)
        assert archive_index(sim) == first, "Reverse archive swipe did not reselect the first resident"
        sim.tap("archive.previous")
        assert archive_index(sim) != first, "Previous archive control did not wrap"
    sim.tap("menu.back")
    assert "biology.specimen" in sim.controls() and label_ink(sim, returned_region) == biology_ink, (
        "Archive back did not return to the biology page"
    )


def buy_and_release(sim, cost=0):
    before = sim.meta()
    sim.tap("biology.add")
    after = sim.meta()
    assert after.fish_count == before.fish_count + 1, "Purchase did not add one resident"
    assert after.points == before.points - cost, "Purchase debit differed from the price"
    archive(sim)
    sim.tap("biology.release")
    assert sim.meta().fish_count == before.fish_count, "Release did not remove one resident"


def biology_paths(sim, board, theme):
    sim.init(board)
    sim.open_menu()
    open_tab(sim, "scape")
    separate_themes = "scape.themes" in sim.controls()
    if separate_themes:
        sim.tap("scape.themes")
    sim.tap(f"scape.theme.{theme}")
    assert sim.meta().theme == theme, (sim.board()["label"], "theme selection did not apply", theme)
    if separate_themes and "scape.theme.0" in sim.controls():
        sim.tap("menu.back")
    open_tab(sim, "biology")

    locked = {}
    for species in range(SPECIES_COUNT):
        locked[species] = selection(sim, species, set())
        move(sim, species, 1, gesture=False)
    assert len(set(locked.values())) == SPECIES_COUNT, (sim.board()["label"], theme, "missing distinct species pages")
    check_selection(sim, SILVERFISH, set(), locked)

    for species in range(SILVERFISH, ANGELFISH):
        move(sim, species, 1, gesture=False)
    check_selection(sim, ANGELFISH, set(), locked)
    balance = sim.meta().points
    assert balance < COSTS[ANGELFISH]
    sim.tap("biology.unlock", allow_disabled=True)
    assert sim.meta().points == balance, "An unaffordable unlock changed the balance"
    sim.add_points(1000)
    balance = sim.meta().points
    sim.tap("biology.unlock")
    assert sim.meta().points == balance - COSTS[ANGELFISH], "Angelfish unlock did not debit 25 points"
    move(sim, ANGELFISH, 1, gesture=False)
    check_selection(sim, MANTA_RAY, set(), locked)

    for species in range(MANTA_RAY, SILVERFISH, -1):
        move(sim, species, -1, gesture=True)
        check_selection(sim, species - 1, set(), locked)

    for species, cost in enumerate(COSTS):
        before = sim.meta()
        archive(sim, multiple=species == SILVERFISH)
        if species in EGGS:
            sim.tap("biology.unlock", allow_disabled=True)
            assert sim.meta().points == before.points and sim.meta().fish_count == before.fish_count
        else:
            if cost and species != ANGELFISH:
                sim.tap("biology.unlock")
                assert sim.meta().points == before.points - cost, (sim.board()["label"], species, "unlock debit")
                archive(sim)
            buy_and_release(sim)
        move(sim, species, 1, gesture=species % 2 == 1)

    check_selection(sim, SILVERFISH, set(), locked)


def fixture_paths(sim):
    sim.close_menu()
    sim.lib.sim_menu_fixture()
    open_biology(sim)

    starters = sim.meta().fish_count
    sim.tap("biology.release")
    assert sim.meta().fish_count == starters, "One tap released an adult without confirmation"
    move(sim, SILVERFISH, 1, gesture=True)
    move(sim, SILVERFISH + 1, -1, gesture=True)
    sim.tap("biology.release")
    assert sim.meta().fish_count == starters, "Changing pages did not cancel release confirmation"
    sim.tick(frames=24, dt_us=133_000)
    sim.tap("biology.release")
    assert sim.meta().fish_count == starters, "Release confirmation never expired"
    sim.tap("biology.release")
    assert sim.meta().fish_count == starters - 1, "Valid release confirmation left the adult in the tank"
    sim.tap("biology.add")
    assert sim.meta().fish_count == starters

    revealed = set(EGGS)
    reference = {}
    for species in range(SPECIES_COUNT):
        pixels = array("H", sim.crop(*sim.region("biology.specimen_art")))
        assert any(pixel != pixels[0] for pixel in pixels[1:]), (sim.board()["label"], species, "blank specimen")
        if species in revealed:
            buy_and_release(sim, COSTS[species])
        reference[species] = selection(sim, species, revealed)
        move(sim, species, 1, gesture=False)
    assert len(set(reference.values())) == SPECIES_COUNT
    check_selection(sim, SILVERFISH, revealed, reference)

    next_id = "biology.slot.1" if "biology.slot.1" in sim.controls() else "biology.next"
    next_control = sim.point(next_id)
    if "menu.back" in sim.controls() and next_id == "biology.next":
        x, y = next_control
        sim.swipe((x, y), (x + 19, y))
        check_selection(sim, SILVERFISH + 1, revealed, reference)
        sim.swipe((8, y), (1, y))
        check_selection(sim, SILVERFISH, revealed, reference)
        sim.swipe((x, y), (x - 50, y))
        check_selection(sim, SILVERFISH + 1, revealed, reference)
        sim.tap("biology.previous")
        before = sim.meta().fish_count
        x, y = sim.point("biology.add")
        sim.swipe((x, y), (x + 20, y))
        assert sim.meta().fish_count == before, "Paging tolerance leaked into stocking"
    sim.touch(1, next_control)
    sim.touch(2, (-1, -1))
    sim.touch(0, next_control)
    check_selection(sim, SILVERFISH, revealed, reference)
    return revealed, reference


def capacity_paths(sim):
    before = sim.meta()
    for count in range(before.fish_count, before.fish_cap):
        sim.tap("biology.add")
        assert sim.meta().fish_count == count + 1
    sim.tap("biology.add", allow_disabled=True)
    assert sim.meta().fish_count == before.fish_cap, "Count limit admitted another resident"
    for count in range(before.fish_cap, before.fish_count, -1):
        sim.tap("biology.release")
        assert sim.meta().fish_count == count - 1
    for species in range(MANTA_RAY):
        move(sim, species, 1, gesture=True)
    capacity = sim.board()["capacity_halves"]
    count_without_mantas = before.fish_count
    allowed = (capacity - count_without_mantas) // 4
    for count in range(allowed):
        sim.tap("biology.add")
        assert sim.meta().fish_count == count_without_mantas + count + 1
    sim.tap("biology.add", allow_disabled=True)
    assert sim.meta().fish_count == count_without_mantas + allowed, "Volume limit admitted another manta"
    for _ in range(allowed):
        sim.tap("biology.release")
    sim.tap("biology.release", allow_disabled=True)
    assert sim.meta().fish_count == count_without_mantas
    for species in range(MANTA_RAY, SILVERFISH, -1):
        move(sim, species, -1, gesture=True)


def stress_navigation(sim, revealed, reference, rounds):
    before = sim.meta()
    for _ in range(before.fish_count, before.fish_cap):
        sim.tap("biology.add")
    original_count = sim.meta().fish_count
    assert original_count == before.fish_cap, "Pressure fixture did not fill the tank"
    sim.lib.sim_grow_weeds()
    check_selection(sim, SILVERFISH, revealed, reference)
    sim.close_menu()
    busy = b"TT:STATE busy 1\n"
    sim.lib.sim_usb_companion(busy, len(busy))
    sim.tick(frames=45)
    open_biology(sim)
    current = SILVERFISH
    actions = 0
    elapsed_schedule = (1_000, 20_000, 35_000, 83_000)
    for cycle in range(rounds):
        for direction in (1, -1):
            for page in range(SPECIES_COUNT):
                delay = elapsed_schedule[(cycle + page) % len(elapsed_schedule)]
                current = move(sim, current, direction, (cycle + page) % 2 == 0, delay)
                check_selection(sim, current, revealed, reference)
                actions += 1
        archive(sim, multiple=True)
        check_selection(sim, current, revealed, reference)
        assert sim.meta().fish_count == original_count, "Menu navigation changed the resident count"
        sim.close_menu()
        open_biology(sim)
        check_selection(sim, current, revealed, reference)
    return actions


def transit_probe(sim):
    probe = (ctypes.c_float * 9)()
    sim.lib.sim_transit_probe(probe)
    x, _, width, _, count, departing, newest_x, arriving, departing_x = probe
    return {"left": x, "right": x + width, "count": int(count), "departing": int(departing),
            "newest_x": newest_x, "arriving": bool(arriving), "departing_x": departing_x}


def transit_paths(sim, board):
    sim.lib.sim_transit_probe.argtypes = [ctypes.POINTER(ctypes.c_float)]
    sim.lib.sim_stock_fish.argtypes = [ctypes.c_int]
    sim.lib.sim_release_fish.argtypes = [ctypes.c_int]
    sim.init(board)
    sim.tick(10)
    before = transit_probe(sim)
    assert sim.lib.sim_stock_fish(SILVERFISH) == 0, "Starter species could not be stocked"
    entering = transit_probe(sim)
    assert entering["count"] == before["count"] + 1, "A stocked fish was not counted at once"
    assert entering["arriving"], "A stocked fish did not swim in"
    assert not entering["left"] <= entering["newest_x"] <= entering["right"], "A stocked fish appeared inside the tank"
    for _ in range(750):
        sim.tick()
        if not transit_probe(sim)["arriving"]:
            break
    settled = transit_probe(sim)
    assert not settled["arriving"], "A stocked fish never finished swimming in"
    assert settled["left"] <= settled["newest_x"] <= settled["right"], "A stocked fish stopped outside the tank"

    assert sim.lib.sim_release_fish(SILVERFISH), "Release found no silverfish"
    leaving = transit_probe(sim)
    assert leaving["count"] == settled["count"] - 1, "A released fish still counted as a resident"
    assert leaving["departing"] == 1, "A released fish vanished instead of swimming out"
    last_x = leaving["departing_x"]
    for _ in range(750):
        sim.tick()
        probe = transit_probe(sim)
        if not probe["departing"]:
            break
        last_x = probe["departing_x"]
    assert not transit_probe(sim)["departing"], "A released fish never left the tank"
    assert not leaving["left"] < last_x < leaving["right"], "A released fish disappeared inside the tank"


def check_language_setup(lib, board, geometry):
    sim = HostSimulator(lib, geometry=geometry)
    for language in ("zh", "en"):
        with tempfile.TemporaryDirectory(dir=run.SIM_DIR / "build") as folder:
            lib.sim_configure_storage(str(Path(folder).resolve()).encode())
            try:
                sim.init(board)
                assert {"language.zh", "language.en"} <= sim.controls().keys()
                sim.swipe((100, 20), (100, 140))
                assert sim.meta().menu_open, "Swipe dismissed the first-boot picker"

                # An aquarium save must not count as a language choice.
                assert lib.sim_stock_fish(SILVERFISH) == 0
                sim.tick(frames=20, dt_us=125_000)
                snapshot, = Path(folder).rglob("aquarium_v6")
                marker = snapshot.with_name("language_done")
                assert not marker.exists()
                residents = sim.meta().fish_count
                lib.sim_reset()
                assert sim.meta().fish_count == residents
                sim.tap(f"language.{language}")
                assert "aquarium.menu" in sim.controls()

                # Restart before the delayed aquarium save can run.
                lib.sim_reset()
                assert "aquarium.menu" in sim.controls()
                assert marker.read_bytes() == b"\x01"
                assert snapshot.with_name("language").read_bytes() == (b"\x01" if language == "en" else b"\x00")
            finally:
                lib.sim_configure_storage(b"")


def main():
    parser = argparse.ArgumentParser(description="TermTank Host menu route and pressure checks")
    parser.add_argument("--stress-rounds", type=int, default=8, help="cycles through all species in both directions per board/theme")
    parser.add_argument("--board", help="exercise only this board, by slug or display name")
    parser.add_argument("--english", action="store_true", help="select English on the touchscreen before each replay")
    parser.add_argument("--geometry", action="store_true", help="audit visible control geometry during replay")
    args = parser.parse_args()
    if not __debug__:
        parser.error("Run without Python optimization so assertions are enabled")
    if args.stress_rounds < 1:
        parser.error("--stress-rounds must be positive")
    if run.needs_build():
        run.build_library()
    geometry = None
    if args.geometry:
        from control_geometry import GeometryAudit

        geometry = GeometryAudit(check_label_width=args.english)
    sim = HostSimulator(run.load_library(), geometry=geometry, english=args.english)
    boards = [board for board in sim.boards if not args.board or args.board in (board["slug"], board["label"])]
    if not boards:
        parser.error(f"Unknown board {args.board!r}")
    for entry in boards:
        board = entry["index"]
        check_language_setup(sim.lib, board, geometry)
        actions = 0
        for theme in range(THEME_COUNT):
            biology_paths(sim, board, theme)
            if theme == 0:
                capacity_paths(sim)
            revealed, reference = fixture_paths(sim)
            actions += stress_navigation(sim, revealed, reference, args.stress_rounds)
        run_control_paths(sim, board)
        transit_paths(sim, board)
        print(f"{entry['label']}: {THEME_COUNT} themes x {SPECIES_COUNT} species, {actions} checked pressure-test pages, "
              "scape/system/clock/prism/network routes and swim-in/out passed", flush=True)
    if geometry is not None:
        geometry.report()


if __name__ == "__main__":
    main()
