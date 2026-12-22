#!/usr/bin/env python3
"""检查 Markdown 文档中的 AI 过程残留。需要 Python 3.11+，无第三方依赖。

用法：
    python tools/doclint.py FILE...     检查指定文件（pre-commit 传入暂存文件）
    python tools/doclint.py --all       检查仓库中所有被 git 跟踪的文件
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tomllib
from collections.abc import Iterator
from dataclasses import dataclass
from fnmatch import fnmatchcase
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = ROOT / ".doclint.toml"
LOCAL_CONFIG = ROOT / ".doclint.local.toml"

FENCE = re.compile(r"^\s{0,3}(`{3,}|~{3,})")
INLINE_CODE = re.compile(r"(`+)(.+?)\1")
IGNORE_NEXT = re.compile(r"<!--\s*doclint-ignore-next-line(?::\s*([\w\s,-]*?))?\s*-->")
IGNORE_FILE = re.compile(r"<!--\s*doclint-ignore-file(?::\s*([\w\s,-]*?))?\s*-->")


@dataclass
class Rule:
    id: str
    message: str
    regex: re.Pattern[str]
    allow: list[re.Pattern[str]]
    allow_in: list[str]
    scan_code: bool


@dataclass
class Config:
    include: list[str]
    exclude: list[str]
    rules: list[Rule]


def compile_rule(raw: dict) -> Rule:
    parts = [re.escape(p) for p in raw.get("phrases", [])] + list(raw.get("patterns", []))
    if not parts:
        raise ValueError(f"规则 {raw.get('id')} 没有 phrases 或 patterns")
    return Rule(
        id=raw["id"],
        message=raw.get("message", ""),
        regex=re.compile("|".join(f"(?:{p})" for p in parts), re.IGNORECASE),
        allow=[re.compile(p, re.IGNORECASE) for p in raw.get("allow", [])],
        allow_in=list(raw.get("allow_in", [])),
        scan_code=bool(raw.get("scan_code", False)),
    )


def load_config() -> Config:
    data = tomllib.loads(CONFIG.read_text(encoding="utf-8"))
    include = list(data.get("include", ["*.md"]))
    exclude = list(data.get("exclude", []))
    raw_rules = list(data.get("rule", []))
    if LOCAL_CONFIG.exists():
        local = tomllib.loads(LOCAL_CONFIG.read_text(encoding="utf-8"))
        exclude += local.get("exclude", [])
        raw_rules += local.get("rule", [])
    return Config(include, exclude, [compile_rule(r) for r in raw_rules])


def matches_any(path: str, patterns: list[str]) -> bool:
    return any(fnmatchcase(path, p) for p in patterns)


def parse_ids(group: str | None) -> set[str] | None:
    """None 表示全部规则。"""
    if not group or not group.strip():
        return None
    return {s.strip() for s in group.split(",") if s.strip()}


def markdown_lines(text: str) -> Iterator[tuple[str, str]]:
    """保留原文供路径检查使用，并在正文中屏蔽代码以保持列号和豁免范围准确。"""
    fence: str | None = None
    for line in text.splitlines():
        match = FENCE.match(line)
        if fence is not None:
            if match and match.group(1).startswith(fence) and not line[match.end():].strip():
                fence = None
            yield line, ""
        elif match:
            fence = match.group(1)
            yield line, ""
        else:
            yield line, INLINE_CODE.sub(lambda m: " " * len(m.group(0)), line)


def is_allowed(rule: Rule, text: str, start: int, end: int) -> bool:
    for pattern in rule.allow:
        for m in pattern.finditer(text):
            if m.start() <= start and m.end() >= end:
                return True
    return False


def scan_file(path: Path, rel: str, rules: list[Rule]) -> list[str]:
    text = path.read_text(encoding="utf-8-sig", errors="replace")

    lines = list(markdown_lines(text))
    skipped: set[str] = set()
    for _, prose in lines:
        for match in IGNORE_FILE.finditer(prose):
            ids = parse_ids(match.group(1))
            if ids is None:
                return []
            skipped.update(ids)
    active = [r for r in rules if r.id not in skipped and not matches_any(rel, r.allow_in)]

    findings: list[str] = []
    pending_ignore: set[str] | None = set()
    for lineno, (line, prose) in enumerate(lines, 1):
        ignore_here = pending_ignore
        next_match = IGNORE_NEXT.search(prose)
        pending_ignore = parse_ids(next_match.group(1)) if next_match else set()
        if ignore_here is None:
            continue
        for rule in active:
            if rule.id in ignore_here:
                continue
            target = line if rule.scan_code else prose
            for m in rule.regex.finditer(target):
                if is_allowed(rule, target, m.start(), m.end()):
                    continue
                findings.append(
                    f"{rel}:{lineno}:{m.start() + 1}: [{rule.id}] {rule.message}：「{m.group(0)}」"
                )
    return findings


def tracked_files() -> list[str]:
    out = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    return out.decode("utf-8").split("\0")[:-1]


def to_rel(arg: str) -> str | None:
    path = Path(arg).resolve()
    try:
        return path.relative_to(ROOT).as_posix()
    except ValueError:
        return None


def main() -> int:
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except AttributeError:
        pass

    parser = argparse.ArgumentParser(description="检查文档中的 AI 过程残留")
    parser.add_argument("files", nargs="*")
    parser.add_argument("--all", action="store_true", help="检查所有被 git 跟踪的文件")
    args = parser.parse_args()

    config = load_config()
    rels = tracked_files() if args.all else [r for r in map(to_rel, args.files) if r]
    rels = [
        r for r in rels
        if matches_any(r, config.include) and not matches_any(r, config.exclude)
    ]

    findings: list[str] = []
    for rel in rels:
        path = ROOT / rel
        if path.is_file():
            findings += scan_file(path, rel, config.rules)

    for line in findings:
        print(line)
    if findings:
        print(f"\n共 {len(findings)} 处。请改写相关内容，确属误报时请向维护者说明。")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
