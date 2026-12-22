from itertools import combinations


COMPACT_SQUARE = 3

MINIMUM_MM = {
    "aquarium.menu": 3.90,
    "aquarium.clock": 9.63,
    "menu.tab": 5.92,
    "menu.close": 5.16,
    "menu.back": 6.11,
    "biology.previous": 6.11,
    "biology.next": 6.11,
    "biology.specimen": 12.22,
    "biology.add": 7.45,
    "biology.release": 7.45,
    "biology.unlock": 7.45,
    "biology.slot": 10.02,
    "biology.group_next": 6.41,
    "archive.previous": 5.73,
    "archive.next": 5.73,
    "scape.weed": 6.11,
    "scape.theme": 5.73,
    "scape.themes": 5.92,
    "system.language": 3.9,
    "language": 6.0,
    "system.network": 5.16,
    "system.clock": 6.83,
    "system.prism": 6.83,
    "system.clock_enabled": 6.83,
    "system.prism_enabled": 6.83,
    "system.sonar": 9.93,
    "system.brightness": 4.54,
    "clock.enabled": 6.11,
    "clock.time_sync": 6.11,
    "clock.smart_night": 6.11,
    "clock.hour": 5.92,
    "clock.minute": 5.92,
    "clock.timezone": 6.11,
    "prism.enabled": 6.11,
    "prism.mirror": 6.95,
    "prism.viewport": 6.34,
    "network.back": 4.01,
    "network.close": 6.18,
    "network.refresh": 2.93,
    "network.rescan": 3.25,
    "network.manual": 3.90,
    "network.open": 3.90,
    "network.phone_setup": 3.90,
    "network.row": 3.72,
    "network.console": 2.77,
    "network.forget": 2.86,
    "network.retry": 2.86,
    "network.cancel_join": 2.86,
    "network.cancel": 3.98,
    "network.confirm": 3.98,
    "network.console_toggle": 5.92,
    "network.console_clear": 5.35,
    "keyboard.ssid": 4.58,
    "keyboard.password": 4.58,
    "keyboard.toggle_password": 4.58,
    "keyboard.previous": 4.20,
    "keyboard.next": 4.20,
    "keyboard.case": 4.20,
    "keyboard.space": 4.20,
    "keyboard.delete": 4.20,
    "keyboard.key": 4.20,
    "keyboard.back": 4.39,
    "keyboard.connect": 4.39,
    "phone.back": 4.01,
    "phone.close": 3.44,
    "phone.action": 4.28,
    "phone.restart": 4.39,
    "phone.details": 4.01,
    "phone.qr": 4.01,
}
COMMON = {
    "aquarium.menu", "menu.tab", "menu.close", "menu.back", "system.network", "system.clock", "system.prism",
    "network.back", "network.close", "network.confirm", "keyboard.back", "keyboard.connect", "phone.back", "phone.close",
    "phone.details", "phone.qr", "scape.themes",
}


def category(control_id):
    for prefix in ("clock.hour", "clock.minute", "clock.timezone", "prism.mirror", "prism.viewport"):
        if control_id.startswith(prefix + "_"):
            return prefix
    parts = control_id.split(".")
    while parts:
        name = ".".join(parts)
        if name in MINIMUM_MM:
            return name
        parts.pop()
    return control_id


def rect(shape):
    return shape["x"], shape["y"], shape["x"] + shape["w"], shape["y"] + shape["h"]


def intersect(*rectangles):
    return (
        max(r[0] for r in rectangles), max(r[1] for r in rectangles),
        min(r[2] for r in rectangles), min(r[3] for r in rectangles),
    )


def overlaps(area):
    return area[0] < area[2] and area[1] < area[3]


def inside_shape(shape, x, y):
    x0, y0, x1, y1 = rect(shape)
    if not (x0 <= x < x1 and y0 <= y < y1):
        return False
    radius = min(shape["radius"], (min(shape["w"], shape["h"]) - 1) // 2)
    dx = max(x0 + radius - x, x - (x1 - 1 - radius), 0)
    dy = max(y0 + radius - y, y - (y1 - 1 - radius), 0)
    return dx * dx + dy * dy <= radius * radius


def inside_panel(board, x, y):
    if board["shape"] != 1:
        return True
    dx = x - board["width"] // 2
    dy = y - board["height"] // 2
    return dx * dx + dy * dy <= (min(board["width"], board["height"]) // 2) ** 2


def signature(controls):
    return tuple(
        (item["id"], item["visible"], item["enabled"], item["landmark"], *(
            (tuple(geometry.items()) if geometry else ()) for geometry in (item["draw"], item["hit"], item["clip"])
        ))
        for item in controls
    )


class GeometryAudit:
    def __init__(self, check_label_width=False):
        self.check_label_width = check_label_width
        self.pages = set()
        self.checked = {}
        self.warnings = {}
        self.classes = set()
        self.text = {}

    def check(self, board, controls):
        key = (board["slug"], signature(controls))
        if key in self.pages:
            return
        self.pages.add(key)
        panel = (0, 0, board["width"], board["height"])
        mm_x = board["width_mm"] / board["width"]
        mm_y = board["height_mm"] / board["height"]
        touchscreen = []
        ids = set()
        for item in controls:
            if not item["visible"]:
                continue
            name = item["id"]
            if name == "layout.text":
                bounds = rect(item["draw"])
                clip = rect(item["clip"]) if item["clip"] else panel
                if clip != panel:
                    assert intersect(clip, panel) == clip, (board["slug"], "text viewport outside framebuffer", clip)
                    if intersect(clip, bounds) != bounds:
                        continue
                assert intersect(bounds, panel) == bounds, (
                    board["slug"], "text outside framebuffer", item["label"], bounds
                )
                if self.check_label_width or board["layout"] == COMPACT_SQUARE:
                    label_area = rect(item["hit"])
                    assert label_area[0] <= bounds[0] <= bounds[2] <= label_area[2], (
                        board["slug"], "text exceeds its layout width", item["label"], bounds, label_area
                    )
                self.text[board["slug"]] = self.text.get(board["slug"], 0) + 1
                continue
            assert name and name not in ids, (board["slug"], "duplicate or empty control ID", name)
            ids.add(name)
            draw = rect(item["draw"])
            hit = rect(item["hit"])
            if item["landmark"]:
                assert overlaps(intersect(draw, panel)), (board["slug"], name, "empty landmark", draw)
                continue
            clip = rect(item["clip"]) if item["clip"] else panel
            assert intersect(clip, panel) == clip, (board["slug"], name, "clip outside framebuffer", clip)
            visible = intersect(draw, clip)
            effective = intersect(hit, clip)
            assert overlaps(visible) and overlaps(effective), (board["slug"], name, "empty hit shape or drawing")
            if not item["clip"]:
                assert draw == visible and hit == effective, (board["slug"], name, "outside framebuffer", draw, hit)
            x, y = (effective[0] + effective[2] - 1) // 2, (effective[1] + effective[3] - 1) // 2
            if item["enabled"]:
                assert inside_panel(board, x, y), (board["slug"], name, "hit center outside panel", (x, y))
                touchscreen.append((name, item["hit"], effective))
            short_side = min((hit[2] - hit[0]) * mm_x, (hit[3] - hit[1]) * mm_y)
            kind = category(name)
            self.classes.add(kind)
            if effective != hit:
                continue
            floor = MINIMUM_MM.get(kind)
            assert floor is not None, (board["slug"], name, "size class needs a measured floor")
            assert short_side + 0.00501 >= floor, (board["slug"], name, "below stage-0 minimum mm", short_side, floor)
            self.checked[board["slug"]] = self.checked.get(board["slug"], 0) + 1
            if kind in COMMON and short_side < 7.0:
                issue = (board["slug"], kind)
                self.warnings[issue] = min(short_side, self.warnings.get(issue, 7.0))

        for (first, a, area_a), (second, b, area_b) in combinations(touchscreen, 2):
            overlap = intersect(area_a, area_b)
            if not overlaps(overlap):
                continue
            for y in range(overlap[1], overlap[3]):
                for x in range(overlap[0], overlap[2]):
                    assert not (inside_panel(board, x, y) and inside_shape(a, x, y) and inside_shape(b, x, y)), (
                        board["slug"], first, second, "overlapping hit shapes", (x, y)
                    )

    def report(self):
        assert self.checked, "Geometry walk did not measure any controls"
        for board, count in sorted(self.checked.items()):
            print(f"{board}: {count} control dimensions and {self.text.get(board, 0)} text bounds checked")
        for (board, kind), short_side in sorted(self.warnings.items()):
            print(f"{board}: {kind} short side {short_side:.2f} mm (target 7.00 mm)")
        print(f"Control geometry passed: {len(self.pages)} distinct layouts, {len(self.classes)} size classes")
