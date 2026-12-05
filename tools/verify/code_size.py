"""Physical source-line scanning and baseline evaluation (stdlib only)."""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
from typing import Iterable

LIMIT = 500
SOURCE_SUFFIXES = {
    ".c", ".cc", ".cxx", ".cpp", ".h", ".hh", ".hpp", ".hxx",
    ".m", ".mm", ".js", ".mjs", ".cjs", ".ts", ".tsx", ".svelte",
    ".py", ".ps1", ".sh",
}
EXCLUDED_DIRS = {
    ".git", ".hg", ".svn", ".trae", "node_modules", "third_party",
    "3rdparty", "dist", "experience-library", "__pycache__", ".venv",
    "venv", "coverage", ".svelte-kit",
}
EXCLUDED_PREFIXES = ("build", "cmake-build-")


@dataclass(frozen=True)
class SourceFile:
    path: str
    lines: int


@dataclass(frozen=True)
class SizeReport:
    scanned: int
    over_limit: tuple[SourceFile, ...]
    errors: tuple[str, ...]

    @property
    def ok(self) -> bool:
        return not self.errors


def is_excluded(relative: str) -> bool:
    parts = relative.split("/")
    directories = parts[:-1]
    if any(part in EXCLUDED_DIRS for part in directories):
        return True
    return any(part.startswith(EXCLUDED_PREFIXES) for part in directories)


def physical_lines(path: Path) -> int:
    return len(path.read_bytes().splitlines())


def scan_sources(root: Path) -> list[SourceFile]:
    files: list[SourceFile] = []
    for path in root.rglob("*"):
        if not path.is_file() or path.suffix.lower() not in SOURCE_SUFFIXES:
            continue
        relative = path.relative_to(root).as_posix()
        if is_excluded(relative):
            continue
        files.append(SourceFile(relative, physical_lines(path)))
    return sorted(files, key=lambda item: item.path)


def load_baseline(path: Path) -> tuple[dict[str, dict], list[str]]:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        return {}, [f"无法读取基线 {path}: {exc}"]
    if not isinstance(document, dict) or not isinstance(document.get("files"), dict):
        return {}, [f"基线 {path} 必须包含 files 对象"]
    entries = document["files"]
    errors: list[str] = []
    for name, entry in entries.items():
        if not isinstance(name, str) or not name or name.startswith("/") or ".." in name.split("/"):
            errors.append(f"基线路径不安全: {name!r}")
            continue
        if not isinstance(entry, dict):
            errors.append(f"{name}: 基线项必须是对象")
            continue
        if not isinstance(entry.get("lines"), int) or entry["lines"] <= LIMIT:
            errors.append(f"{name}: 基线 lines 必须是 >{LIMIT} 的整数")
        if entry.get("action") not in {"split", "remove"}:
            errors.append(f"{name}: action 必须是 split 或 remove")
    return entries, errors


def evaluate(
    sources: Iterable[SourceFile],
    baseline: dict[str, dict],
    *,
    require_zero: bool = False,
) -> SizeReport:
    current = {item.path: item.lines for item in sources}
    over = tuple(item for item in sources if item.lines > LIMIT)
    errors: list[str] = []

    for item in over:
        entry = baseline.get(item.path)
        if entry is None:
            errors.append(
                f"{item.path}: {item.lines} 行，超过 {LIMIT} 且未登记；"
                "新文件不得超限"
            )
            continue
        allowed = entry["lines"]
        if item.lines > allowed:
            errors.append(
                f"{item.path}: {item.lines} 行，超过基线 {allowed}；"
                "存量文件只允许减少"
            )
        if require_zero:
            errors.append(f"{item.path}: 发布前仍超限（{item.lines} 行）")

    for name, entry in sorted(baseline.items()):
        lines = current.get(name)
        if lines is None:
            errors.append(
                f"{name}: 已不存在，请从 code_size_baseline.json 删除该记录"
            )
        elif lines <= LIMIT:
            errors.append(
                f"{name}: 已降至 {lines} 行，请从基线销账；"
                f"处置={entry.get('action')}"
            )

    return SizeReport(len(current), over, tuple(errors))
