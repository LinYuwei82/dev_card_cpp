#!/usr/bin/env bash
# 编译 DevCard 2 Windows NSIS 安装包。
# 用法：packaging/windows/build_nsis.sh <win64 负载目录> [输出目录]
# 版本号唯一真值：仓库根 VERSION.txt（不接受第二个版本参数）。
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "用法：$0 <win64 负载目录> [输出目录]" >&2
  exit 2
fi

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "$script_dir/../.." && pwd)"
source_root="$(cd "$1" && pwd)"
output_dir="${2:-$repo_root/dist-nsis}"

for required in DevCard.exe devcard-server.exe fonts; do
  if [[ ! -e "$source_root/$required" ]]; then
    echo "负载缺少：$source_root/$required" >&2
    exit 3
  fi
done

version="$(tr -d '[:space:]' < "$repo_root/VERSION.txt")"
if [[ -z "$version" ]]; then
  echo "VERSION.txt 为空" >&2
  exit 4
fi

command -v makensis >/dev/null 2>&1 || {
  echo "未找到 makensis；请先安装 NSIS（brew install makensis）" >&2
  exit 5
}

mkdir -p "$output_dir"

# macOS/Linux 的 makensis 依赖 UTF-8 locale 才能正确读取中文；
# 和 -INPUTCHARSET UTF8 一起使用，缺一不可。
export LANG="${NSIS_LOCALE:-en_US.UTF-8}"
export LC_ALL="$LANG"

makensis -INPUTCHARSET UTF8 \
  -DAPP_VERSION="$version" \
  -DSOURCE_ROOT="$source_root" \
  -DOUTPUT_DIR="$output_dir" \
  "$script_dir/devcard2.nsi"

target="$output_dir/DevCard2-$version-setup.exe"
if [[ ! -f "$target" ]]; then
  echo "未生成预期产物：$target" >&2
  exit 6
fi

echo "产物：$target"
shasum -a 256 "$target" 2>/dev/null || sha256sum "$target"
