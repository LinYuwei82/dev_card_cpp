#!/usr/bin/env python3
"""clang-tidy 基线棘轮：存量违规记账，新增违规阻断。

用法：
  python3 tools/verify/tidy_gate.py /tmp/tidy.log
  python3 tools/verify/tidy_gate.py /tmp/tidy.log --update

基线按“文件|检查项|消息（数字归一化）”计数，行号移动或复杂度数值变化不会误报；
同一文件新增一个超阈值 lambda 会使计数增加并失败。clang-diagnostic-* 是配置/
编译错误，永远不进基线，出现即失败。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
TIMESTAMP = re.compile(r"^\d{4}-\d\d-\d\dT[0-9:.]+Z ")
DIAG = re.compile(r"^(.*?):(\d+):(\d+): (error|warning): (.*?) \[([^\]]+)\]$")
TOP_DIRS = ("core", "server", "shell", "tests", "modules")


def relativize(path: str, repo_root: Path) -> str:
    try:
        return Path(path).resolve().relative_to(repo_root.resolve()).as_posix()
    except ValueError:
        pass
    normalized = path.replace("\\", "/")
    for top in TOP_DIRS:
        marker = f"/{top}/"
        index = normalized.find(marker)
        if index != -1:
            return normalized[index + 1 :]
    return normalized


def parse(log_path: Path, repo_root: Path) -> tuple[Counter[str], Counter[str]]:
    entries: Counter[str] = Counter()
    hard_errors: Counter[str] = Counter()
    for raw in log_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = TIMESTAMP.sub("", ANSI.sub("", raw)).strip()
        match = DIAG.match(line)
        if not match:
            continue
        path, _line, _column, _severity, message, check = match.groups()
        check = check.split(",")[0].strip()
        rel = relativize(path, repo_root)
        if check.startswith("clang-diagnostic-"):
            hard_errors[f"{rel}|{check}|{message}"] += 1
            continue
        normalized = re.sub(r"\d+", "#", message)
        entries[f"{rel}|{check}|{normalized}"] += 1
    return entries, hard_errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    parser.add_argument("--baseline", type=Path, default=Path("tools/verify/tidy_baseline.json"))
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    parser.add_argument("--update", action="store_true")
    args = parser.parse_args()

    if not args.log.is_file():
        print(f"找不到 clang-tidy 日志：{args.log}", file=sys.stderr)
        return 2

    entries, hard_errors = parse(args.log, args.repo_root)
    total = sum(entries.values())

    if args.update:
        args.baseline.parent.mkdir(parents=True, exist_ok=True)
        payload = {"version": 1, "entries": dict(sorted(entries.items()))}
        args.baseline.write_text(
            json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )
        print(f"基线已更新：{total} 条存量违规 -> {args.baseline}")
        return 0

    if hard_errors:
        print("clang-tidy 配置/编译错误（不参与基线）：", file=sys.stderr)
        for key, count in sorted(hard_errors.items()):
            print(f"  x{count} {key}", file=sys.stderr)
        return 1

    if not args.baseline.is_file():
        print(f"缺少基线文件：{args.baseline}；先运行 --update", file=sys.stderr)
        return 2

    baseline = json.loads(args.baseline.read_text(encoding="utf-8")).get("entries", {})
    regressions = {
        key: count - baseline.get(key, 0)
        for key, count in entries.items()
        if count > baseline.get(key, 0)
    }
    improvements = {
        key: baseline[key] - entries.get(key, 0)
        for key in baseline
        if entries.get(key, 0) < baseline[key]
    }

    for key, delta in sorted(improvements.items()):
        print(f"改善 {delta} 条（可更新基线销账）：{key}")

    if regressions:
        print("新增 clang-tidy 违规：", file=sys.stderr)
        for key, delta in sorted(regressions.items()):
            print(f"  +{delta} {key}", file=sys.stderr)
        return 1

    print(f"clang-tidy 基线通过：{total} 条存量违规，无新增")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
