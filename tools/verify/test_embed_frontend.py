#!/usr/bin/env python3
"""Tests for the Vite dist embedding generator."""

from __future__ import annotations

import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location(
    "embed_frontend", Path(__file__).with_name("embed_frontend.py")
)
assert SPEC and SPEC.loader
embed = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(embed)


class EmbedFrontendTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name) / "dist"
        (self.root / "assets").mkdir(parents=True)

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_recursively_encodes_binary_and_hashes(self) -> None:
        html = b'<!doctype html><script src="/assets/a.js"></script>'
        script = b"const \xe4\xb8\xad = 1;\x00\xff"
        (self.root / "index.html").write_bytes(html)
        (self.root / "assets/a-abc.js").write_bytes(script)
        assets = embed.collect(self.root)
        by_path = {item["path"]: item for item in assets}
        self.assertEqual(by_path["/assets/a-abc.js"]["size"], len(script))
        self.assertEqual(by_path["/assets/a-abc.js"]["sha256"],
                         hashlib.sha256(script).hexdigest())
        self.assertEqual(by_path["/assets/a-abc.js"]["mime"],
                         "text/javascript; charset=utf-8")
        generated = embed.generate(assets)
        self.assertIn('"/index.html"', generated)
        self.assertIn('"/assets/a-abc.js"', generated)
        self.assertIn(script.hex(), generated)

    def test_manifest_mime_and_webmanifest(self) -> None:
        (self.root / "index.html").write_bytes(b"<html></html>")
        (self.root / "site.webmanifest").write_bytes(b"{}")
        (self.root / "font.woff2").write_bytes(b"w")
        assets = {item["path"]: item for item in embed.collect(self.root)}
        self.assertIn("manifest+json", assets["/site.webmanifest"]["mime"])
        self.assertEqual(assets["/font.woff2"]["mime"], "font/woff2")

    def test_requires_index_and_rejects_missing_root(self) -> None:
        with self.assertRaises(ValueError):
            embed.collect(self.root)
        (self.root / "index.html").unlink(missing_ok=True)
        with self.assertRaises(ValueError):
            embed.collect(self.root / "missing")

    def test_generation_is_deterministic(self) -> None:
        (self.root / "index.html").write_bytes(b"<html>ok</html>")
        first = embed.generate(embed.collect(self.root))
        second = embed.generate(embed.collect(self.root))
        self.assertEqual(first, second)
        self.assertLess(first.count("const kAsset"), 100)


if __name__ == "__main__":
    unittest.main()
