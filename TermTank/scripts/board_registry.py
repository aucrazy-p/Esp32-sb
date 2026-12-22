import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
SUPPORT_LEVELS = ("Official", "Community", "Experimental")


def firmware_boards():
    boards = {}
    identifiers = set()
    for path in sorted((ROOT / "boards").glob("*/*/board.json")):
        if not path.with_name("board.cpp").is_file():
            continue
        board = json.loads(path.read_text(encoding="utf-8"))
        if not isinstance(board, dict):
            raise ValueError(f"{path}: board definition must be an object")
        slug = board.get("slug")
        if not isinstance(slug, str) or not re.fullmatch(r"[a-z][a-z0-9_.-]*", slug) or slug == "all":
            raise ValueError(f"{path}: invalid board slug {slug!r}")
        if slug != path.parent.name or slug in boards:
            raise ValueError(f"{path}: board slug must be unique and match the directory")
        identifier = re.sub(r"[^a-z0-9_]", "_", slug)
        if identifier in identifiers:
            raise ValueError(f"{path}: duplicate C++ identifier {identifier!r}")
        identifiers.add(identifier)
        if board.get("support") not in SUPPORT_LEVELS:
            raise ValueError(f"{path}: invalid board support level")
        if not board.get("name") or not board.get("vendor"):
            raise ValueError(f"{path}: missing board name or vendor")
        if type(board.get("flash_mb")) is not int or board["flash_mb"] <= 0:
            raise ValueError(f"{path}: flash_mb must be a positive integer")
        if type(board.get("ci_stress", False)) is not bool:
            raise ValueError(f"{path}: ci_stress must be a boolean")
        boards[slug] = board
    if not boards:
        raise ValueError("No registered firmware boards")
    return boards


def release_boards():
    return {slug: board for slug, board in firmware_boards().items() if board["support"] != "Experimental"}


def firmware_matrix():
    boards = firmware_boards()
    entries = [{"board": slug, "root": "build", "flags": ""} for slug in boards]
    entries.extend(
        {"board": slug, "root": "build/stress", "flags": "-DTT_STRESS=ON -DTT_CRASH_CHECKS=ON"}
        for slug, board in boards.items()
        if board.get("ci_stress", False)
    )
    return {"include": entries}


if __name__ == "__main__":
    print(json.dumps(firmware_matrix()))
