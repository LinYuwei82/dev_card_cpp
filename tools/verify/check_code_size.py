#!/usr/bin/env python3
"""Check first-party source size against the ratchet baseline."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

from code_size import LIMIT, evaluate, load_baseline, scan_sources


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--root", type=Path, default=Path(__file__).resolve().parents[2],
        help="仓库根目录（测试可指向临时目录）",
    )
    parser.add_argument(
        "--baseline", type=Path, default=None,
        help="基线 JSON，默认 <root>/tools/verify/code_size_baseline.json",
    )
    parser.add_argument(
        "--require-zero", action="store_true",
        help="发布模式：基线中不允许仍存在超限文件",
    )
    parser.add_argument("--json", action="store_true", dest="as_json")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    root = args.root.resolve()
    baseline_path = args.baseline or root / "tools/verify/code_size_baseline.json"
    baseline, errors = load_baseline(baseline_path)
    report = evaluate(
        scan_sources(root), baseline, require_zero=args.require_zero
    )
    errors.extend(report.errors)

    if args.as_json:
        import json
        print(json.dumps({
            "root": str(root),
            "limit": LIMIT,
            "scanned": report.scanned,
            "over_limit": [
                {"path": item.path, "lines": item.lines}
                for item in report.over_limit
            ],
            "errors": errors,
            "ok": not errors,
        }, ensure_ascii=False, indent=2))
    else:
        for item in report.over_limit:
            entry = baseline.get(item.path)
            state = "未登记" if entry is None else entry.get("action", "?")
            print(f"{item.path}: {item.lines} 行 [{state}]")
        for message in errors:
            print(f"FAIL: {message}", file=sys.stderr)
        print(
            f"{'OK' if not errors else 'FAIL'}: 扫描 {report.scanned} 个文件，"
            f"{len(report.over_limit)} 个超过 {LIMIT} 行，"
            f"基线 {len(baseline)} 项，错误 {len(errors)} 个"
        )
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
