#!/usr/bin/env bash
# CSMoE-iOS 一键出包：编译 + 打包成未签名 ipa（供 Sideloadly / AltStore / TrollStore 自签安装）
# 用法: bash ios-build/build_ipa.sh /path/to/CSMoE-v22-firstkill
set -euo pipefail

ROOT="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
CONFIG="${CONFIG:-Release}"
SCHEME="CSMoE-iOS"
PROJ="$ROOT/Xcode-iOS/CSMoE-iOS.xcodeproj"
OUT="$ROOT/Xcode-iOS/build-ipa"

say() { printf '\033[1;36m[ios]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[错误]\033[0m %s\n' "$*" >&2; exit 1; }

[[ "$(uname -s)" == "Darwin" ]] || die "只能在 macOS 上编译 iOS 包（当前：$(uname -s)）"
command -v xcodebuild >/dev/null || die "找不到 xcodebuild"
command -v cmake >/dev/null || die "找不到 cmake"

say "Xcode: $(xcodebuild -version | tr '\n' ' ')"
say "SDK:   $(xcrun --sdk iphoneos --show-sdk-version 2>/dev/null || echo '未找到 iphoneos SDK')"
say "CMake: $(cmake --version | head -1)"

[[ -d "$PROJ" ]] || die "找不到工程：$PROJ"
[[ -f "$ROOT/SDL2/include/SDL.h" ]] || die "SDL2 源码不在：$ROOT/SDL2/include/SDL.h"
[[ -d "$ROOT/SDL2/Xcode-iOS" ]] || die "SDL2 里没有 Xcode-iOS/SDL/SDL.xcodeproj，版本不对"
[[ -f "$ROOT/cmake/ios.toolchain.cmake" ]] || die "缺少 cmake/ios.toolchain.cmake"

for d in "$ROOT/CSMoE-Full" "$ROOT/Xcode-iOS/Resources/maps"; do
    if [[ ! -d "$d" ]]; then
        say "警告：$d 不存在，先建空目录让构建通过"
        mkdir -p "$d"
    fi
done

rm -rf "$OUT"
mkdir -p "$OUT"

say "开始编译（$CONFIG / iphoneos / arm64）"

set +e
xcodebuild \
    -project "$PROJ" \
    -scheme "$SCHEME" \
    -configuration "$CONFIG" \
    -sdk iphoneos \
    -destination 'generic/platform=iOS' \
    -derivedDataPath "$OUT/dd" \
    CODE_SIGNING_ALLOWED=NO \
    CODE_SIGNING_REQUIRED=NO \
    CODE_SIGN_IDENTITY="" \
    build 2>&1 | tee "$OUT/xcodebuild.log"
STATUS=${PIPESTATUS[0]}
set -e

if [[ $STATUS -ne 0 ]]; then
    printf '\n'
    die "编译失败，完整日志：$OUT/xcodebuild.log"
fi

PRODUCTS="$OUT/dd/Build/Products/${CONFIG}-iphoneos"
APP="$(find "$PRODUCTS" -maxdepth 1 -name '*.app' -print -quit 2>/dev/null || true)"
[[ -n "${APP:-}" && -d "$APP" ]] || die "构建成功但没找到 .app（看 $PRODUCTS）"
APP_NAME="$(basename "$APP")"

say "打包 ipa：$APP_NAME"
rm -rf "$OUT/Payload"
mkdir -p "$OUT/Payload"
cp -R "$APP" "$OUT/Payload/$APP_NAME"

IPA="$OUT/${APP_NAME%.app}-${CONFIG}-unsigned.ipa"
( cd "$OUT/Payload" && zip -qry "$IPA" "$APP_NAME" )
say "完成：$IPA"
ls -lh "$IPA"
