#!/usr/bin/env python3
"""Tests for the source-size ratchet without touching repository files."""

from __future__ import annotations

import json
from pathlib import Path
import tempfile
import unittest

from code_size import evaluate, load_baseline, scan_sources


class CodeSizeTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write(self, relative: str, lines: int) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("\n" * (lines - 1) + "x\n", encoding="utf-8")
        return path

    def baseline(self, **entries: dict) -> dict:
        return {
            name: {"lines": lines, "action": action}
            for name, (lines, action) in entries.items()
        }

    def test_new_over_limit_file_fails(self) -> None:
        self.write("src/new.cpp", 501)
        report = evaluate(scan_sources(self.root), {})
        self.assertFalse(report.ok)
        self.assertIn("未登记", report.errors[0])

    def test_existing_file_cannot_grow(self) -> None:
        self.write("old.cpp", 510)
        baseline = self.baseline(**{"old.cpp": (505, "split")})
        growing = evaluate(scan_sources(self.root), baseline)
        self.assertTrue(any("超过基线" in error for error in growing.errors))
        self.write("old.cpp", 505)
        stable = evaluate(scan_sources(self.root), baseline)
        self.assertTrue(stable.ok, stable.errors)

    def test_reduced_or_deleted_file_must_leave_baseline(self) -> None:
        path = self.write("old.cpp", 510)
        baseline = self.baseline(**{"old.cpp": (510, "remove")})
        path.unlink()
        deleted = evaluate(scan_sources(self.root), baseline)
        self.assertTrue(any("已不存在" in error for error in deleted.errors))
        self.write("old.cpp", 500)
        reduced = evaluate(scan_sources(self.root), baseline)
        self.assertTrue(any("请从基线销账" in error for error in reduced.errors))

    def test_require_zero_rejects_remaining_debt(self) -> None:
        self.write("old.py", 501)
        baseline = self.baseline(**{"old.py": (501, "remove")})
        report = evaluate(scan_sources(self.root), baseline, require_zero=True)
        self.assertTrue(any("发布前仍超限" in error for error in report.errors))

    def test_generated_third_party_and_build_dirs_are_ignored(self) -> None:
        self.write("third_party/lib/x.cpp", 5000)
        self.write("build/generated/web_assets.cpp", 5000)
        self.write("frontend/node_modules/x.js", 5000)
        self.write("src/generated.rs", 5000)
        self.write("src/actual.ts", 10)
        report = scan_sources(self.root)
        self.assertEqual([item.path for item in report], ["src/actual.ts"])

    def test_baseline_rejects_unsafe_paths_and_invalid_action(self) -> None:
        path = self.root / "baseline.json"
        path.write_text(json.dumps({"files": {
            "../escape.cpp": {"lines": 900, "action": "remove"},
            "ok.cpp": {"lines": 400, "action": "split"},
        }}), encoding="utf-8")
        entries, errors = load_baseline(path)
        self.assertIn("../escape.cpp", entries)
        self.assertTrue(any("不安全" in error for error in errors))
        self.assertTrue(any(">500" in error for error in errors))

    def test_physical_bytes_split_lines_handles_crlf(self) -> None:
        path = self.root / "win.ps1"
        path.write_bytes(b"a\r\nb\r\nc\r\n")
        self.assertEqual(scan_sources(self.root)[0].lines, 3)


if __name__ == "__main__":
    unittest.main()
