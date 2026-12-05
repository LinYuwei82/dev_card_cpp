#!/bin/bash
# DevCard 2 macOS Release 构建入口。
# 用法：tools/mac/build.sh [--skip-frontend] [--jobs N]
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PRESET="macos-release"
BUILD_DIR="$REPO_ROOT/build/release"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

while [ "$#" -gt 0 ]; do
  case "$1" in
    --skip-frontend) export DEVCARD_SKIP_FRONTEND=1; shift ;;
    --jobs) JOBS="${2:?缺少任务数}"; shift 2 ;;
    -h|--help) sed -n '2,6p' "$0"; exit 0 ;;
    *) echo "未知参数：$1" >&2; exit 2 ;;
  esac
done

[ "$(uname -s)" = Darwin ] || { echo "仅支持 macOS" >&2; exit 3; }
command -v cmake >/dev/null || { echo "缺少 cmake" >&2; exit 3; }
command -v ninja >/dev/null || { echo "缺少 ninja" >&2; exit 3; }
command -v node >/dev/null || { echo "缺少 Node.js 22+" >&2; exit 3; }
command -v npm >/dev/null || { echo "缺少 npm" >&2; exit 3; }

if [ "${DEVCARD_SKIP_FRONTEND:-0}" != 1 ]; then
  cd "$REPO_ROOT/frontend"
  if [ ! -d node_modules ] || [ package-lock.json -nt node_modules/.package-lock.json ]; then
    npm ci
  fi
  npm run check
  npm test -- --run
  npm run build
fi

cd "$REPO_ROOT"
cmake --preset "$PRESET"
cmake --build --preset "$PRESET" --parallel "$JOBS"
ctest --test-dir "$BUILD_DIR" --output-on-failure -j2

APP="$BUILD_DIR/shell/fenestra/DevCard2.app"
SERVER="$BUILD_DIR/server/devcard-server"
[ -x "$APP/Contents/MacOS/DevCard2" ] || { echo "缺少 $APP" >&2; exit 1; }
[ -x "$SERVER" ] || { echo "缺少 $SERVER" >&2; exit 1; }
echo "构建完成：$APP"
echo "服务端：$SERVER"
