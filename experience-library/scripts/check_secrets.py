#!/usr/bin/env python3
"""经验库提交前脱敏扫描：命中疑似敏感信息时以非零状态退出。

用法（在 DevCard 仓库根目录）：
    python3 experience-library/scripts/check_secrets.py
    python3 experience-library/scripts/check_secrets.py --staged
    python3 experience-library/scripts/check_secrets.py 文件...

独立 clone 经验库时，默认扫描整个经验库；作为子目录时也只扫描该目录，
避免把 DevCard 业务测试中的假凭据、公钥夹具或第三方代码当成泄漏。
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

SCRIPT_PATH = Path(__file__).resolve()
LIBRARY_ROOT = SCRIPT_PATH.parent.parent.resolve()
SELF_PATH = SCRIPT_PATH

RULES = [
    (
        "凭据赋值",
        re.compile(
            r"(?i)\b(password|passwd|token|secret|api[_-]?key)\b\s*[:=]\s*\S+"
        ),
    ),
    ("私钥文件头", re.compile(r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----")),
    (
        "SSH 口令",
        re.compile(
            r"(?i)(sshpass\s+-p|sshpasswd|ssh_pass(?:word)?|passphrase)\s*[:=]?\s*\S+"
        ),
    ),
    (
        "Apple 专用密码",
        re.compile(r"\b[a-zA-Z]{4}-[a-zA-Z]{4}-[a-zA-Z]{4}-[a-zA-Z]{4}\b"),
    ),
    (
        "内网地址",
        re.compile(
            r"\b(?:10\.\d{1,3}\.\d{1,3}\.\d{1,3}"
            r"|192\.168\.\d{1,3}\.\d{1,3}"
            r"|172\.(?:1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})\b"
        ),
    ),
    (
        "URL 用户信息",
        re.compile(r"\b[a-zA-Z][a-zA-Z0-9+.-]*://[^/\s:@]+:[^/\s@]+@"),
    ),
]

SKIP_DIRS = {".git", "__pycache__"}


def git_toplevel() -> Path | None:
    result = subprocess.run(
        ["git", "-C", str(LIBRARY_ROOT), "rev-parse", "--show-toplevel"],
        capture_output=True,
        text=True,
    )
    if result.returncode == 0 and result.stdout.strip():
        return Path(result.stdout.strip()).resolve()
    return None


def iter_worktree():
    for path in LIBRARY_ROOT.rglob("*"):
        if not path.is_file():
            continue
        if any(part in SKIP_DIRS for part in path.relative_to(LIBRARY_ROOT).parts):
            continue
        if path.resolve() == SELF_PATH:
            continue
        yield path


def iter_staged(root: Path):
    result = subprocess.run(
        ["git", "-C", str(root), "diff", "--cached", "--name-only", "--diff-filter=ACM"],
        capture_output=True,
        text=True,
        check=True,
    )
    for rel in result.stdout.splitlines():
        if not rel.strip():
            continue
        path = (root / rel).resolve()
        try:
            path.relative_to(LIBRARY_ROOT)
        except ValueError:
            continue
        if path != SELF_PATH and path.is_file():
            yield path


def display_path(path: Path) -> str:
    try:
        return str(path.relative_to(LIBRARY_ROOT))
    except ValueError:
        return str(path)


def scan(paths) -> int:
    hits = 0
    scanned = 0
    for path in paths:
        try:
            raw = path.read_bytes()
        except OSError:
            continue
        if b"\x00" in raw[:4096]:
            continue
        scanned += 1
        text = raw.decode("utf-8", errors="ignore")
        for lineno, line in enumerate(text.splitlines(), 1):
            for name, pattern in RULES:
                if pattern.search(line):
                    hits += 1
                    masked = pattern.sub("***", line.strip())[:200]
                    print(f"{display_path(path)}:{lineno}: [{name}] {masked}")
    if hits == 0:
        print(f"经验库脱敏扫描完成：{scanned} 个文件，未发现疑似敏感信息。")
    return hits


def main() -> int:
    parser = argparse.ArgumentParser(description="经验库提交前脱敏扫描")
    parser.add_argument("paths", nargs="*", help="要扫描的文件，缺省扫描整个经验库")
    parser.add_argument("--staged", action="store_true", help="只扫描暂存区中属于经验库的文件")
    args = parser.parse_args()

    if args.paths:
        files = [
            Path(p).resolve()
            for p in args.paths
            if Path(p).is_file() and Path(p).resolve() != SELF_PATH
        ]
    elif args.staged:
        root = git_toplevel()
        if root is None:
            print("当前不在 Git 工作树中，无法使用 --staged。", file=sys.stderr)
            return 2
        files = list(iter_staged(root))
    else:
        files = list(iter_worktree())

    hits = scan(files)
    if hits:
        print(f"\n发现 {hits} 处疑似敏感信息，请脱敏后重试。", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
