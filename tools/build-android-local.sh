#!/usr/bin/env bash
# Локальная сборка Android APK с реальной игрой.
#
# Образ диска используется ТОЛЬКО на этой машине и только на этапе рекомпиляции
# (генерация ppc/). Инструмент ничего никуда не выгружает: не коммитит образ,
# не копирует его в рабочие каталоги CI, не отправляет в сеть.
#
# Использование:
#   HEROES_DISC_IMAGE=/path/to/Sonic Heroes.rvz ./tools/build-android-local.sh
#   ./tools/build-android-local.sh /path/to/Sonic Heroes.rvz
#
# Что делает:
#   1) находит/проверяет образ (аргумент, переменная окружения или disc/ — она в .gitignore);
#   2) печатает XXH3-128 образа, если собран инструмент tools/disc_hash (или даёт инструкцию);
#   3) требует, чтобы ppc/ уже был сгенерирован локально (рекомпилятор — отдельный инструмент);
#   4) собирает debug APK + юнит-тесты локально и печатает путь к APK.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_DIR="$ROOT/platforms/android"
DISC_IMAGE="${1:-${HEROES_DISC_IMAGE:-}}"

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
# Канонический вывод даёт tools/disc_hash (он читает образ тем же способом, что
# borealis::disc::verify, и печатает high64||low64). Если он собран — используем;
# иначе печатаем инструкцию и продолжаем без хеша.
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

# --- 3. ppc/ (генерируется ТОЛЬКО локально, вне git) -------------------------
if [ -d "$ROOT/ppc" ] && [ -n "$(ls -A "$ROOT/ppc" 2>/dev/null)" ]; then
  info "ppc/ найден ($(ls "$ROOT/ppc" | wc -l) файлов)"
else
  cat >&2 <<'MSG'
error: ppc/ не найден или пуст.
  Рекомпиляция из образа — отдельный этап, он выполняется ТОЛЬКО на твоей машине
  (рекомпилятор поставляется отдельно и не входит в этот репозиторий).
  Сгенерируй ppc/ из СВОЕГО дампа, положи в ./ppc/ (в .gitignore) и перезапусти скрипт.
MSG
  exit 1
fi

# --- 4. Окружение -------------------------------------------------------------
command -v java >/dev/null || fail "java не найдена (нужен JDK 17)"
java -version 2>&1 | head -n1 | sed 's/^/    /'
if ! command -v gradle >/dev/null; then
  echo "warning: gradle не в PATH — используй ./gradlew или установи Gradle 8.9"
fi

# --- 5. Сборка ----------------------------------------------------------------
cd "$ANDROID_DIR"
gradle :app:assembleDebug :app:testDebugUnitTest --no-daemon

APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"
info "готово: $APK"
info "установка на устройство: adb install -r \"$APK\""
info "при первом запуске: кнопка «Загрузить образ диска (ISO/RVZ)…» → выбери тот же образ"
