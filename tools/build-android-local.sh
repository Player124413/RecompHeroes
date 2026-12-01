#!/usr/bin/env bash
# Локальная сборка Android APK с реальной игрой.
#
# Образ диска используется ТОЛЬКО на этой машине на этапе рекомпиляции
# (генерация ppc/) и/или экспорта game/. Инструмент ничего никуда не выгружает:
# не коммитит образ, не копирует его наружу, не отправляет в сеть, не трогает CI.
#
# Использование:
#   HEROES_DISC_IMAGE=/path/to/Sonic Heroes.rvz ./tools/build-android-local.sh
#   ./tools/build-android-local.sh /path/to/Sonic Heroes.rvz
#   SH_PPC_DIR=/abs/path/to/ppc ./tools/build-android-local.sh   # нестандартное расположение ppc/
#
# Что делает:
#   1) находит/проверяет образ (аргумент, переменная окружения или disc/ — она в .gitignore);
#   2) печатает XXH3-128 образа, если собран инструмент tools/disc_hash (или даёт инструкцию);
#   3) убеждается, что lib/SDL на месте (vendored SDL 3.4.4 — как на десктопе);
#   4) проверяет, что ppc/ сгенерирован локально (рекомпилятор — отдельный инструмент, у владельца);
#   5) собирает APK в режиме ENGINE (arm64-v8a, SDLActivity, libmain.so) и прогоняет юнит-тесты;
#   6) печатает команды для установки на устройство и пуша game/ (см. tools/android-install.sh).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_DIR="$ROOT/platforms/android"
DISC_IMAGE="${1:-${HEROES_DISC_IMAGE:-}}"
PPC_DIR="${SH_PPC_DIR:-$ROOT/ppc}"

fail() { echo "error: $*" >&2; exit 1; }
info() { echo "==> $*"; }

# --- 1. Образ ---------------------------------------------------------------
if [ -z "$DISC_IMAGE" ] && [ -d "$ROOT/disc" ]; then
  DISC_IMAGE="$(find "$ROOT/disc" -maxdepth 1 -type f \
      \( -iname '*.iso' -o -iname '*.rvz' -o -iname '*.gcm' -o -iname '*.ciso' -o -iname '*.gcz' \) \
      | head -n1 || true)"
fi
[ -n "$DISC_IMAGE" ] || fail "укажи образ: $0 /path/to/disc.iso  (или HEROES_DISC_IMAGE=/path/to/disc.iso)"
[ -f "$DISC_IMAGE" ] || fail "образ не найден: $DISC_IMAGE"
info "образ: $DISC_IMAGE ($(du -h "$DISC_IMAGE" | cut -f1))"

case "$(readlink -f "$DISC_IMAGE")" in
  "$ROOT"/*)
    echo "warning: образ лежит внутри репозитория (disc/ в .gitignore). Лучше держать его вне репо." ;;
esac

# --- 2. Хеш (best effort) ----------------------------------------------------
DISC_HASH_BIN=""
for c in "$ROOT/build-harness/disc_hash" "$ROOT/tools/disc_hash" /tmp/disc_hash; do
  if [ -x "$c" ]; then DISC_HASH_BIN="$c"; break; fi
done
if [ -n "$DISC_HASH_BIN" ]; then
  info "XXH3-128: $("$DISC_HASH_BIN" "$DISC_IMAGE")"
else
  cat <<'MSG'
warning: инструмент disc_hash не найден — хеш пропущен.
  Собрать: c++ -O2 tools/disc_hash.cpp $(pkg-config --cflags --libs nod xxhash 2>/dev/null || echo "-lnod -lxxhash") -o /tmp/disc_hash
  Запуск:  /tmp/disc_hash /path/to/disc.rvz
  Вывод (32 hex, high64||low64) вписывается в pc/src/heroes_disc.cpp → AcceptedDiscs.
MSG
fi

# --- 3. Vendored SDL3 ---------------------------------------------------------
if [ -f "$ROOT/lib/SDL/include/SDL3/SDL.h" ]; then
  info "lib/SDL на месте"
else
  fail "lib/SDL не найден. Выполни: git clone --depth 1 --branch release-3.4.4 https://github.com/libsdl-org/SDL lib/SDL"
fi

# --- 4. ppc/ (генерируется ТОЛЬКО локально, вне git) --------------------------
if [ -f "$PPC_DIR/ppc_config.h" ]; then
  info "ppc/ найден ($PPC_DIR; $(ls "$PPC_DIR" | wc -l) файлов)"
else
  cat >&2 <<MSG
error: $PPC_DIR/ppc_config.h не найден.
  Рекомпиляция из образа — отдельный этап, выполняется ТОЛЬКО на твоей машине:
    tools/shexport "$DISC_IMAGE" ./game          # образ -> game/ (однократно)
    build/main/bin/heroesrecomp ./game/sys/main.dol config/G9SE8P.map ./ppc config/recomp.ini
  Затем перезапусти этот скрипт (или укажи SH_PPC_DIR=/path/to/ppc).
MSG
  exit 1
fi

# --- 5. game/ (экспорт образа для запуска на устройстве) -----------------------
if [ -f "$ROOT/game/sys/main.dol" ]; then
  info "game/ уже экспортирована"
else
  cat <<EOF
note: game/ не найдена в \$ROOT/game — собрать игру можно и без неё,
      но для ЗАПУСКА на устройстве game/ нужна (см. шаг 6 и tools/android-install.sh):
        tools/shexport "$DISC_IMAGE" ./game
EOF
fi

# --- 6. Окружение и сборка -----------------------------------------------------
command -v java >/dev/null || fail "java не найдена (нужен JDK 17)"
java -version 2>&1 | head -n1 | sed 's/^/    /'
if ! command -v gradle >/dev/null; then
  echo "warning: gradle не в PATH — используй ./gradlew или установи Gradle 8.9"
fi

cd "$ANDROID_DIR"
# Режим ENGINE выбирается автоматически по наличию ppc/ppc_config.h; -PSH_MODE=engine
# форсирует его (и упадёт с понятной ошибкой, если ppc/ нет). Юнит-тесты в engine-режиме
# пустые (StubStatusTest относится к stub) — это ожидаемо.
gradle :app:assembleDebug :app:testDebugUnitTest -PSH_PPC_DIR="$PPC_DIR" --no-daemon

APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"
info "готово: $APK"
cat <<EOF

Установка на устройство (debug APK):
  adb install -r "$APK"

Экспорт game/ на устройство (один раз после установки):
  ./tools/android-install.sh game        # пушит ./game в files/ приложения

Логи:
  adb logcat -s SDL SonicHeroes
EOF
