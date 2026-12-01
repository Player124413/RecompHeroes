#!/usr/bin/env bash
# Установка debug APK на устройство и пуш экспортированной game/ в приватный
# каталог приложения (files/) через adb + run-as (работает только для debuggable
# сборок — debug APK такой). Ничего не отправляется в сеть; образ не нужен.
#
# Использование:
#   ./tools/android-install.sh [game_dir]     # default: ./game
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME_DIR="${1:-$ROOT/game}"
APK="$ROOT/platforms/android/app/build/outputs/apk/debug/app-debug.apk"
PKG=com.recompheroes.sonic

fail() { echo "error: $*" >&2; exit 1; }
info() { echo "==> $*"; }

command -v adb >/dev/null || fail "adb не найдена (platform-tools в Android SDK)"
[ -f "$APK" ] || fail "APK не найден: $APK (сначала ./tools/build-android-local.sh)"
[ -f "$GAME_DIR/sys/main.dol" ] || fail "$GAME_DIR/sys/main.dol не найден — сначала tools/shexport <образ> $GAME_DIR"

info "установка APK"
adb install -r "$APK"

info "пуш game/ во временную папку /data/local/tmp/game (может занять несколько минут, ~1.3 ГБ)"
adb shell rm -rf /data/local/tmp/game
adb push "$GAME_DIR" /data/local/tmp/game

info "копирование в files/ приложения через run-as"
adb shell run-as "$PKG" sh -c 'mkdir -p files && rm -rf files/game && cp -r /data/local/tmp/game files/game'
adb shell rm -rf /data/local/tmp/game

info "готово. Запускай «Sonic Heroes» на устройстве. Логи: adb logcat -s SDL SonicHeroes"
info "если нужны свежие правки: ./tools/build-android-local.sh && ./tools/android-install.sh"
