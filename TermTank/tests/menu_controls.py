from array import array


def control_point(controls, target, *, allow_disabled=False):
    item = controls.get(target)
    assert item is not None and not item["landmark"], f"Missing visible control {target}"
    assert allow_disabled or item["enabled"], f"Control is disabled: {target}"
    hit = item["hit"]
    left, top = hit["x"], hit["y"]
    right, bottom = left + hit["w"], top + hit["h"]
    if clip := item["clip"]:
        left, top = max(left, clip["x"]), max(top, clip["y"])
        right, bottom = min(right, clip["x"] + clip["w"]), min(bottom, clip["y"] + clip["h"])
    assert left < right and top < bottom, f"Control is outside its clip: {target}"
    return ((left + right) // 2, (top + bottom) // 2)


def open_tab(sim, tab):
    target = f"menu.tab.{tab}"
    if target not in sim.controls():
        sim.tap("menu.back")
    sim.tap(target)


def label_ink(sim, region, minimum_green=26):
    green_mask = 0x07E0
    threshold = minimum_green << 5
    return bytes((pixel & green_mask) >= threshold for pixel in array("H", sim.crop(*region)))


def check_reversible(sim, change, restore, region, label, minimum_green=26):
    initial = label_ink(sim, region, minimum_green)
    assert any(initial), f"{label}: no visible label"
    sim.tap(change)
    assert label_ink(sim, region, minimum_green) != initial, f"{label}: adjustment did not redraw the label"
    sim.tap(restore)
    assert label_ink(sim, region, minimum_green) == initial, f"{label}: reverse adjustment did not restore the label"


def check_scape(sim):
    open_tab(sim, "scape")
    add, remove, trim = "scape.weed.add", "scape.weed.remove", "scape.weed.trim"
    original_count = sim.meta().weed_count
    point = sim.point(remove)
    sim.touch(1, point)
    sim.touch(2, point)
    sim.touch(0, point)
    assert sim.meta().weed_count == original_count, "Cancelled press removed a weed"
    for expected in range(original_count - 1, -1, -1):
        sim.tap(remove)
        assert sim.meta().weed_count == expected, "Remove weed"
    sim.tap(remove, allow_disabled=True)
    sim.tap(trim, allow_disabled=True)
    assert sim.meta().weed_count == 0, "Scape at zero weeds"

    for _ in range(13):
        before = sim.meta().weed_count
        sim.tap(add, allow_disabled=True)
        after = sim.meta().weed_count
        assert after in (before, before + 1), "Add weed count"
        if before and after == before:
            break
    else:
        raise AssertionError("Scape capacity never reached")
    sim.tap(add, allow_disabled=True)
    assert sim.meta().weed_count == after >= original_count, "Scape at capacity"
    sim.lib.sim_grow_weeds()
    before = sim.meta().weed_max_pct
    sim.tap(trim)
    assert sim.meta().weed_max_pct < before, "Trim weeds"
    assert sim.meta().weed_count == after, "Trimming removed a plant"


CHARACTERS = ("abcdefghijklmn", "opqrstuvwxyz", "1234567890-_.@", "!#$%&*()+={}?^", "[]\\|:;\"',/<>~")
CLOSED, LIST, KEYBOARD, FORGET, WELCOME = range(5)
PHONE = 7
SCANNING, SCAN_READY = 1, 2
NO_NETWORK, CONNECTING, CONNECTED, SYNCING, SYNCED, BAD_PASSWORD, NOT_FOUND = range(1, 8)


def check_qr_details(sim, modules, minimum_module):
    if "phone.details" not in sim.controls():
        return
    x, y, width, height = sim.region("phone.qr_code")
    module, remainder = divmod(width, modules + 8)
    assert width == height and not remainder and module >= minimum_module, "QR modules did not fit"
    frame = sim.crop(x, y, width, height)
    pixels = array("H", frame)
    quiet = 4 * module
    light = pixels[0]
    assert light == 0xFFFF
    for row in range(height):
        start = row * width
        strip = pixels[start:start + width]
        border = strip if row < quiet or row >= height - quiet else strip[:quiet] + strip[-quiet:]
        assert all(pixel == light for pixel in border), "Incomplete QR quiet zone"
    assert any(pixel != light for pixel in pixels), "The QR area contained no dark modules"
    sim.tap("phone.details")
    controls = sim.controls()
    assert "phone.qr" in controls and "phone.qr_code" not in controls, "QR and instructions were not separate"
    sim.tap("phone.qr")
    assert sim.crop(x, y, width, height) == frame, "Returning from details changed the QR image"


def check_phone_provision(sim, board, capture=lambda _: None):
    import json
    import run

    state = lambda: run.provision_meta(sim.lib)
    def connect(ssid, password, expected=202):
        body = json.dumps({"ssid": ssid, "password": password}).encode()
        code, _ = run.provision_request(sim.lib, "POST", "/api/prov/connect", body)
        assert code == expected
        sim.tick()

    sim.init(board)
    sim.open_menu()
    sim.tap("menu.tab.system")
    sim.tap("system.network")
    sim.tick(frames=7, dt_us=125_000)
    capture("network-list")
    sim.tap("network.phone_setup")
    sim.tick()
    assert sim.network().page == PHONE and state()["prov_state"] == 2
    capture("join-qr")
    check_qr_details(sim, 29, 4)
    sim.lib.sim_provision_event(1)
    sim.tick()
    assert state()["prov_state"] == 3 and state()["prov_phones"] == 1
    capture("portal-qr")
    check_qr_details(sim, 25, 5)
    sim.lib.sim_provision_event(2)
    sim.tick()
    assert state()["prov_busy"] and state()["prov_phones"] == 0
    sim.lib.sim_provision_event(1)
    connect("x" * 33, "", 400)
    connect("Office-IoT", "1234567", 400)
    connect("ChinaNet-7A2F", "wrongpass")
    assert state()["prov_state"] == 4
    capture("connecting")
    sim.tap("phone.action")
    assert state()["prov_busy"] and state()["prov_state"] == 3
    connect("ChinaNet-7A2F", "wrongpass")
    sim.tick(frames=27, dt_us=125_000)
    assert state()["prov_state"] == 6 and not sim.network().ssid
    capture("failed")
    connect("ChinaNet-7A2F", "aaaaaaaa")
    sim.tick(frames=27, dt_us=125_000)
    assert state()["prov_state"] == 5 and not sim.network().console_online
    capture("connected")
    sim.tick(frames=121, dt_us=125_000)
    assert state()["prov_state"] == 5 and not state()["prov_busy"]
    assert sim.network().online and sim.network().ssid == b"ChinaNet-7A2F"
    assert sim.network().console_online == sim.network().console_enabled
    sim.tap("phone.action")
    assert sim.network().page == LIST
    sim.tap("network.phone_setup")
    sim.tick()
    sim.lib.sim_provision_event(3)
    sim.tick()
    assert state()["prov_state"] == 8 and state()["prov_reason"] == 2 and not state()["prov_busy"]
    capture("timed-out")
    sim.tap("phone.restart")
    sim.tick()
    assert state()["prov_state"] == 2 and state()["prov_busy"]
    sim.tap("phone.action" if "phone.action" in sim.controls() else "phone.back")
    sim.tick()
    assert sim.network().page == LIST and not state()["prov_busy"]
    sim.lib.sim_network_event(6)
    sim.tick()
    assert not sim.network().console_enabled
    sim.tap("network.phone_setup")
    sim.tick()
    connect("missing", "")
    sim.tap("phone.close")
    sim.tick()
    assert not sim.meta().menu_open and not state()["prov_busy"]
    assert not sim.network().console_online and sim.network().ssid == b"ChinaNet-7A2F"

def type_keys(sim, text):
    page = 0
    uppercase = False
    for character in text:
        symbol = character.lower()
        target = next(i for i, keys in enumerate(CHARACTERS) if symbol in keys)
        while target != page:
            sim.tap("keyboard.next")
            page = (page + 1) % len(CHARACTERS)
        if character.isalpha() and uppercase != character.isupper():
            sim.tap("keyboard.case")
            uppercase = not uppercase
        sim.tap(f"keyboard.key.{ord(character)}")


def first_key_crop(sim):
    key = next(name for name in sim.controls() if name.startswith("keyboard.key."))
    x, y = sim.point(key)
    return sim.crop(x - 7, y - 9, 14, 18)


def choose_cafe(sim, check_drag=False):
    target = "network.row.3"
    _, top, _, height = sim.region("network.list")
    bottom = top + height
    for _ in range(sim.network().access_points):
        controls = sim.controls()
        rows = [(key, item["draw"]) for key, item in controls.items() if key.startswith("network.row.")]
        fully_visible = [(key, rect) for key, rect in rows if top <= rect["y"] and rect["y"] + rect["h"] <= bottom]
        if any(key == target for key, _ in fully_visible):
            sim.tap(target)
            return
        assert fully_visible, "Network list did not show a complete row"
        start = sim.point(fully_visible[-1][0])
        step = rows[1][1]["y"] - rows[0][1]["y"] if len(rows) > 1 else height // 2
        end = (start[0], start[1] - step)
        if check_drag:
            meta = sim.meta()
            resting = sim.crop(0, 0, meta.width, meta.height)
            sim.touch(1, start)
            sim.touch(1, (start[0], (start[1] + end[1]) // 2))
            assert sim.crop(0, 0, meta.width, meta.height) != resting, "Network list did not follow the finger"
            sim.touch(1, end)
            sim.touch(0, end)
            assert sim.network().page == LIST and sim.network().status != CONNECTING, (
                "Dragging the list selected a network"
            )
        else:
            sim.swipe(start, end)
    raise AssertionError("Cafe_Guest did not become reachable by list scrolling")


def check_round_key_corner(sim):
    if sim.board()["slug"] != "amoled_1.75c":
        return
    region = sim.region("keyboard.name_text")
    empty = sim.crop(*region)
    sim.tap((70, 174))
    assert sim.crop(*region) == empty, "Transparent key corner accepted a press"
    sim.tap("keyboard.key.97")
    assert sim.crop(*region) != empty, "Visible key center did not enter a character"
    sim.tap("keyboard.delete")
    assert sim.crop(*region) == empty


def check_phone_only_network(sim, settle):
    assert "network.row.0" not in sim.controls()
    sim.tap("network.back")
    assert "network.open" in sim.controls()
    sim.tap("network.phone_setup")
    assert sim.network().page == PHONE
    sim.tap("phone.back")
    settle()
    assert sim.network().page == LIST and "network.manual" not in sim.controls()
    sim.tap("network.open")
    settle()
    choose_cafe(sim, check_drag=True)
    assert sim.network().page == LIST and sim.network().status == CONNECTING, "Open network requested credentials"
    settle()
    assert sim.network().online and sim.network().ssid == b"Cafe_Guest"
    if sim.network().page == WELCOME:
        sim.tap("network.confirm")
    sim.tap("network.back")
    assert sim.network().page == CLOSED
    sim.tap("clock.time_sync")
    settle()
    assert sim.network().ntp and sim.network().synchronized
    sim.tap("clock.time_sync")
    assert not sim.network().ntp and sim.network().online
    sim.tap("menu.back")

    sim.tap("system.network")
    sim.lib.sim_network_event(2)
    settle()
    assert sim.network().status == NOT_FOUND
    sim.tap("network.forget")
    assert sim.network().page == FORGET
    sim.tap("network.cancel")
    sim.tap("network.retry")
    sim.lib.sim_network_event(3)
    settle()
    assert sim.network().online
    sim.tap("network.forget")
    assert sim.network().page == FORGET
    sim.tap("network.cancel")
    assert sim.network().ssid == b"Cafe_Guest"
    sim.tap("network.back")


def check_network(sim, board, capture=lambda _: None):
    net = sim.network
    settle = lambda: sim.tick(frames=7, dt_us=125_000)

    sim.init(board)
    sim.open_menu()
    sim.tap("menu.tab.system")
    assert net().status == NO_NETWORK and not net().ssid
    capture("system")
    sim.tap("system.clock")
    capture("clock")
    sim.tap("clock.time_sync")
    if "network.open" in sim.controls():
        assert net().scan != SCANNING
        sim.tap("network.open")
    sim.lib.sim_network_event(1)
    assert net().page == LIST and net().scan == SCANNING
    capture("scanning")
    if "network.refresh" in sim.controls():
        sim.tap("network.refresh", allow_disabled=True)
    assert net().scan == SCANNING
    settle()
    assert net().scan == SCAN_READY and net().access_points == 0
    capture("no-results")
    sim.tap("network.rescan")
    assert net().scan == SCANNING
    sim.lib.sim_network_event(0)
    settle()
    assert net().access_points == 16
    sim.tap("network.refresh")
    assert net().scan == SCANNING
    settle()

    if "network.manual" not in sim.controls():
        check_phone_only_network(sim, settle)
        return
    sim.tap("network.manual")
    assert net().page == KEYBOARD
    check_round_key_corner(sim)
    sim.tap("keyboard.connect", allow_disabled=True)
    assert net().page == KEYBOARD and not net().ssid, "Empty SSID was accepted"
    type_keys(sim, "Hidden-Lab")
    capture("manual-keyboard")
    sim.tap("keyboard.back")
    sim.tap("network.row.2")
    assert net().page == KEYBOARD, "Secured network did not open the password form"
    initial = first_key_crop(sim)
    sim.tap("keyboard.previous")
    assert first_key_crop(sim) != initial, "Keyboard did not switch pages"
    sim.tap("keyboard.next")
    assert first_key_crop(sim) == initial, "Keyboard did not wrap"
    sim.tap("keyboard.ssid", allow_disabled=True)
    type_keys(sim, "bbbbbbbb")
    masked = sim.crop(*sim.region("keyboard.password_text"))
    sim.tap("keyboard.toggle_password")
    assert sim.crop(*sim.region("keyboard.password_text")) != masked
    sim.tap("keyboard.toggle_password")
    assert sim.crop(*sim.region("keyboard.password_text")) == masked
    sim.tap("keyboard.connect")
    assert net().page == LIST and net().status == CONNECTING
    capture("connecting")
    sim.tap("network.manual", allow_disabled=True)
    assert net().page == LIST
    settle()
    assert net().status == BAD_PASSWORD and net().page == KEYBOARD
    assert sim.crop(*sim.region("keyboard.password_text")) == masked, "Password discarded on authentication failure"
    capture("password-error")
    sim.tap("keyboard.delete")
    sim.tap("keyboard.connect", allow_disabled=True)
    assert net().page == KEYBOARD, "Short password was submitted"
    for _ in range(7):
        sim.tap("keyboard.delete")
    type_keys(sim, "aaaaaaaa")
    sim.tap("keyboard.connect")
    sim.tap("network.cancel_join")
    settle()
    assert not net().ssid and not net().online, "Cancelled connection saved credentials"
    sim.tap("network.row.2")
    type_keys(sim, "aaaaaaaa")
    sim.tap("keyboard.connect")
    settle()
    assert net().page == WELCOME and net().ssid == b"ChinaNet-7A2F" and net().online
    assert net().access_points == 15 and not net().ntp, "Connection changed NTP or left the connected AP in the list"
    capture("welcome")
    sim.tap("network.confirm")
    assert net().page == LIST
    sim.tap("network.back")
    assert net().page == CLOSED
    sim.tap("clock.time_sync")
    settle()
    assert net().ntp and net().synchronized and net().online
    sim.tap("clock.time_sync")
    assert not net().ntp and net().online, "Disabling NTP disconnected Wi-Fi"

    sim.tap("menu.back")
    sim.tap("system.network")
    settle()
    sim.lib.sim_network_event(2)
    settle()
    assert net().page == LIST and net().status == NOT_FOUND and net().ssid == b"ChinaNet-7A2F"
    capture("not-found")
    sim.tap("network.retry")
    assert net().status == CONNECTING
    sim.lib.sim_network_event(3)
    settle()
    assert net().online
    sim.tap("network.forget")
    assert net().page == FORGET
    capture("forget")
    sim.tap("network.cancel")
    assert net().page == LIST and net().online
    sim.tap("network.forget")
    sim.tap("network.confirm")
    settle()
    assert net().scan == SCAN_READY and not net().ssid and not net().online

    choose_cafe(sim, check_drag=True)
    assert net().page == LIST and net().status == CONNECTING, "Open network requested a password"
    settle()
    assert net().page == WELCOME and net().ssid == b"Cafe_Guest"
    sim.tap("network.confirm")

    sim.tap("network.manual")
    type_keys(sim, "5g")
    sim.tap("keyboard.connect")
    settle()
    assert net().page == KEYBOARD and net().ssid == b"Cafe_Guest", "Unavailable SSID replaced the saved network"
    sim.tap("keyboard.back")
    settle()
    sim.tap("network.manual")
    type_keys(sim, "slow")
    sim.tap("keyboard.connect")
    settle()
    assert net().status == CONNECTING
    sim.tick(frames=235, dt_us=133_000)
    assert net().page == KEYBOARD, "Connection timeout did not restore the form"
    sim.tap("keyboard.back")
    settle()
    sim.tap("network.manual")
    type_keys(sim, "Hidden-Lab")
    sim.tap("keyboard.connect")
    settle()
    assert net().page == LIST and net().ssid == b"Hidden-Lab" and net().online
    sim.tap("network.back")
    assert net().page == CLOSED



CONSOLE, CLEAR_PAIRING = 5, 6


def check_console_controls(sim, board, capture=lambda _: None):
    assert sim.network().page == CLOSED and sim.network().online
    sim.tap("system.network")
    sim.tick(frames=7, dt_us=125_000)
    capture("online")
    sim.tap("network.console")
    assert sim.network().page == CONSOLE and sim.network().console_enabled
    capture("console-enabled")
    sim.tap("network.console_toggle")
    meta = sim.network()
    assert not meta.console_enabled and not meta.console_online and meta.online
    capture("console-disabled")
    sim.tap("network.console_clear")
    assert sim.network().page == CLEAR_PAIRING
    capture("console-clear")
    sim.tap("network.cancel")
    assert sim.network().page == CONSOLE
    sim.tap("network.console_clear")
    sim.tap("network.confirm")
    assert sim.network().page == CONSOLE
    sim.tap("network.console_toggle")
    assert sim.network().console_enabled and sim.network().console_online
    sim.tap("network.back")
    sim.tap("network.back")
    assert sim.network().page == CLOSED


def check_system(sim):
    open_tab(sim, "system")
    system = sim.controls()
    separate_brightness = "system.brightness" in system
    if separate_brightness:
        sim.tap("system.brightness")
    brightness_controls = sim.controls()
    if "system.brightness.cycle" in brightness_controls:
        levels = ("cycle",) * 4
    elif "system.brightness.low" in brightness_controls:
        levels = ("low", "medium", "high", "auto")
    else:
        levels = ()
    if levels:
        for button, level in zip(levels, (35, 65, 90)):
            sim.tap(f"system.brightness.{button}")
            assert sim.meta().brightness == level, "Brightness setting"
        sim.tap(f"system.brightness.{levels[-1]}")
        assert sim.meta().brightness in (30, 65), "Automatic brightness"
    if separate_brightness:
        sim.tap("menu.back")

    if "system.sonar" in system:
        rim = (451, 231, 9, 6)
        sim.close_menu()
        assert any(sim.crop(*rim)), "Default sonar rim"
        sim.open_menu()
        sim.tap("system.sonar")
        sim.close_menu()
        assert not any(sim.crop(*rim)), "Disabled sonar rim"
        sim.open_menu()
        sim.tap("system.sonar")

    sim.tap("system.clock")
    night = "clock.smart_night"
    if night in sim.controls():
        check_reversible(sim, night, night, sim.region(night), "Smart night mode")
    sim.tap("clock.enabled")
    assert sim.meta().clock_enabled, "Clock enabled"
    sim.tap("clock.enabled")
    assert not sim.meta().clock_enabled, "Clock disabled"
    for field, landmark, label, green in (
        ("hour", "clock.digits", "Hours", 49),
        ("minute", "clock.digits", "Minutes", 49),
        ("timezone", "clock.utc_offset", "Time zone", 26),
    ):
        route = f"clock.{field}"
        separate = route in sim.controls()
        if separate:
            sim.tap(route)
        up, down = f"{route}_up", f"{route}_down"
        if field == "hour":
            sim.tap(up)
            sim.tap(down)
        check_reversible(sim, up, down, sim.region(landmark), label, minimum_green=green)
        if field == "timezone":
            initial = sim.controls()[landmark]["label"]
            sim.tap(up)
            sim.tap("clock.timezone_cancel")
            assert sim.controls()[landmark]["label"] == initial
            sim.tap(up)
            preview = sim.controls()[landmark]["label"]
            sim.tap("clock.timezone_apply")
            assert sim.controls()[landmark]["label"] == preview != initial
            sim.tap(down)
            sim.tap("clock.timezone_apply")
            assert sim.controls()[landmark]["label"] == initial
        if separate:
            sim.tap("menu.back")
    sim.tap("menu.back")

    if "system.prism" not in system:
        return
    if "system.prism_enabled" in system:
        sim.tap("system.prism_enabled")
        assert sim.meta().prism_enabled, "Prism enabled"
        sim.tap("system.prism_enabled")
        assert not sim.meta().prism_enabled, "Prism disabled"
    sim.tap("system.prism")
    if "prism.enabled" in sim.controls():
        sim.tap("prism.enabled")
        assert sim.meta().prism_enabled, "Prism enabled from calibration"
        if separate_brightness:
            sim.tap("menu.back")
            sim.tap("system.brightness")
            assert "system.brightness.auto" not in sim.controls()
            for name, percent in (("low", 70), ("medium", 95), ("high", 100)):
                sim.tap(f"system.brightness.{name}")
                assert sim.meta().brightness == percent
            sim.tap("menu.back")
            sim.tap("system.prism")
        sim.tap("prism.enabled")
        assert not sim.meta().prism_enabled, "Prism disabled from calibration"
    separate_viewport = "prism.viewport" in sim.controls()
    for axis in ("h", "v"):
        name = f"prism.mirror_{axis}"
        x, y, w, h = sim.region(name)
        region = (x, y, w, h) if separate_viewport else (x + 8, y + 5, w - 16, h - 10)
        check_reversible(sim, name, name, region, f"Mirror {axis}")
    if separate_viewport:
        sim.tap("prism.viewport")
    size = sim.region("prism.viewport_label")
    initial = label_ink(sim, size)
    assert any(initial), "Viewport scale label"
    sim.tap("prism.viewport_up", allow_disabled=True)
    assert label_ink(sim, size) == initial, "Viewport at maximum"
    sizes = {initial}
    for _ in range(6):
        sim.tap("prism.viewport_down")
        sizes.add(label_ink(sim, size))
    assert len(sizes) == 7, "Viewport scale from 100% to 70%"
    minimum = label_ink(sim, size)
    sim.tap("prism.viewport_down", allow_disabled=True)
    assert label_ink(sim, size) == minimum, "Viewport at minimum"
    for _ in range(6):
        sim.tap("prism.viewport_up")
    assert label_ink(sim, size) == initial, "Viewport restored to maximum"
    sim.tap("menu.back")
    if separate_viewport:
        sim.tap("menu.back")


def check_menu_gestures(sim):
    meta = sim.meta()
    bottom = (meta.hot_x + meta.hot_w // 2, meta.hot_y + meta.hot_h // 2)
    sim.swipe(bottom, (bottom[0], bottom[1] - 40))
    assert sim.meta().menu_open, "Open menu by dragging from bottom"
    x, y, w, h = sim.region("menu.header")
    upper = (x + w // 2, y + h // 2)
    sim.swipe(upper, (upper[0], upper[1] + 65))
    assert not sim.meta().menu_open, "Close menu by dragging down"

    center = (meta.width // 2, meta.height // 2)
    for _ in range(6):
        sim.lib.sim_step(100_000, 1, *center)
    sim.lib.sim_step(20_000, 0, *center)
    assert sim.meta().menu_open, "Open menu by long press"
    if sim.region("menu.drawer")[0] <= 3:
        sim.close_menu()
    else:
        sim.tap((3, meta.height // 2))
        assert not sim.meta().menu_open, "Close menu from outside the drawer"


def run_control_paths(sim, board):
    sim.init(board)
    sim.open_menu()
    check_scape(sim)
    check_system(sim)
    sim.close_menu()
    sim.init(board)
    check_menu_gestures(sim)
    check_network(sim, board)
    check_console_controls(sim, board)
    check_phone_provision(sim, board)
