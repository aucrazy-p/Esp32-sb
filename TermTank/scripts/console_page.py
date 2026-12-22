import base64
from pathlib import Path

PLACEHOLDER = b"__SPECIMEN_SHEET__"


def render(html: Path, sheet: Path) -> bytes:
    page = html.read_bytes()
    if page.count(PLACEHOLDER) != 1:
        raise ValueError(f"{html} must contain {PLACEHOLDER.decode()} exactly once")
    return page.replace(PLACEHOLDER, base64.b64encode(sheet.read_bytes()))
