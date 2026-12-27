#!/bin/bash
# folia-pocket 安装脚本：把运行层安装到掌机卡2的 APPS 目录（默认 /mnt/sdcard/Roms/APPS）。
# 用法： sudo bash install.sh [APPS目录]
# 官方 Folia arm64 包：放本目录或设 FOLIA_TGZ=/path/folia-major-<版本>-linux-arm64.tar.gz；
# 若 app/ 已存在且可执行则跳过解压。
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
APPS="${1:-/mnt/sdcard/Roms/APPS}"
DEST="$APPS/folia"
VERSION="${FOLIA_VERSION:-0.8.6}"

die() { echo "[install] $*" >&2; exit 1; }
[ -d "$APPS" ] || die "APPS 目录不存在: $APPS"
mkdir -p "$DEST/bin" "$DEST/home" "$APPS/imgs"

# 1) 运行层文件
install -m 755 "$HERE/Folia.sh"       "$APPS/Folia.sh"
install -m 755 "$HERE/launcher.sh"    "$DEST/launcher.sh"
install -m 644 "$HERE/xorg-fb.conf"   "$DEST/xorg-fb.conf"
install -m 755 "$HERE/update.py"      "$DEST/update.py"
install -m 755 "$HERE/bin/folia-inputd" "$DEST/bin/folia-inputd"
install -m 755 "$HERE/bin/fbtool"     "$DEST/bin/fbtool"
install -m 644 "$HERE/bin/eglshim.so" "$DEST/bin/eglshim.so"
install -m 644 "$HERE/icon/Folia.png" "$APPS/imgs/Folia.png"
echo "[install] 运行层已安装到 $DEST"

# 2) 官方 Folia arm64 包（仅首次）
if [ ! -x "$DEST/app/folia-major" ]; then
    TGZ="${FOLIA_TGZ:-}"
    if [ -z "$TGZ" ] && [ -f "$HERE/folia-major-$VERSION-linux-arm64.tar.gz" ]; then
        TGZ="$HERE/folia-major-$VERSION-linux-arm64.tar.gz"
    fi
    if [ -z "$TGZ" ] || [ ! -f "$TGZ" ]; then
        echo "[install] 未找到官方 arm64 包（app/folia-major 不存在）。" >&2
        echo "  请从 https://github.com/chthollyphile/folia-major/releases 下载" >&2
        echo "  folia-major-$VERSION-linux-arm64.tar.gz 后重试：" >&2
        echo "  FOLIA_TGZ=/path/to/folia-major-$VERSION-linux-arm64.tar.gz bash $0" >&2
        exit 1
    fi
    echo "[install] 解压 $TGZ -> $DEST/app"
    mkdir -p "$DEST/app"
    tar -xzf "$TGZ" --strip-components=1 -C "$DEST/app" || die "解压失败"
    echo "$VERSION" > "$DEST/version"
else
    echo "[install] 已有 $DEST/app/folia-major，跳过应用解压"
fi

echo "[install] 完成。若尚未安装系统依赖 / PipeWire 配置，见 pocket/README.md 第 1 节。"
echo "[install] 之后从 muOS 的 APPS 菜单进入 Folia。"
