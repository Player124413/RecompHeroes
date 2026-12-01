# Android-порт движка Sonic Heroes — план (Phase 0: оценка)

Дата: 2026-12-01. База знаний — фактическая структура репозитория (не догадки):
`CMakeLists.txt`, `docs/linux_port.md`, `runtime/src/platform.h`,
`lib/GXRuntime/graphics/aurora/cmake/Aurora{Dawn,Nod,SDL3}Provider.cmake`,
`lib/GXRuntime/graphics/aurora/lib/*` (Android-ветки), `common/disc_export.cpp`,
`tools/shexport.cpp`, `tools/disc_hash.cpp`.

## TL;DR

- **Это выполнимо** и заметно ближе к Android, чем «с нуля»: ядро рантайма уже имеет
  POSIX-слой, renderer (aurora/Dawn) содержит ветки под Android, prebuilt-пакет Dawn
  **существует** для `android-aarch64`, экспорт `game/` из собственного образа описан
  и реализован (`tools/shexport`, `common/disc_export.cpp`).
- **Но**: в этом репозитории игра в APK не собиралась никогда. Это отдельный
  многоэтапный проект; «скачай ISO → получи игру в APK» не появится ни в публичном
  CI, ни сразу вообще (нет движка под Android и нет `ppc/`).
- **Главное открытое решение — ABI** (см. §4). Пока зафиксировано: APK — stub;
  x86_64-only (рекомпиляция emit x86-64) — **не догма**, к анализу ниже.

## 1. Что УЖЕ существует (проверено)

| Компонент | Состояние |
|---|---|
| Сборка Linux (чертёж порта) | `docs/linux_port.md`, `tools/build-linux.sh`: clang/gcc, `-mavx2 -mfma`, AVX2-require, POSIX-ветка в CMakeLists (Threads+dl, без gdiplus/winmm), `SONIC` запускался в WSL (intro/menu/stage03 с HUD, лавapipe) |
| Платформенный слой | `runtime/src/platform.h` + `platform_posix.cpp`: guest-memory mmap (`Reserve`/`Commit`, 4 ГБ резервация), волокна через `ucontext` (стек mmap + guard page), `CLOCK_MONOTONIC`, idle-condvar, SDL-потоки с именами, Shift-JIS FST имена через iconv (CP932), `/proc/self/exe`, SDL message box как ErrorBox |
| Установщик образа | `installer_posix.cpp` + `ui_posix.cpp` (SDL3-окно): выбор `ISO/RVZ/CISO/GCM/GCZ/WIA/nkit.iso` → `ExportDisc` (проверка ID `G9SE8P`, SHA-1 `main.dol` + 18 REL) → `game/`. `tools/shexport.cpp` — CLI-вариант того же для сборки в CI/ручного экспорта |
| Рекомпилятор | `recomp/` (героесрекомпилятор, in-tree) — `heroesrecomp game/sys/main.dol config/G9SE8P.map ppc config/recomp.ini`; CMake target есть, собирается хоть на Windows, хоть на Linux |
| ppc/ | **отсутствует** — генерируется только на машине владельца из его дампа; в git не хранится (и не будет) |
| Renderer aurora (GXRuntime) | **Android-aware**: `window.cpp`/`device.cpp`/`dawn/BackendBinding.cpp`/`webgpu/gpu.cpp` — ветки `SDL_PLATFORM_ANDROID` (ANativeWindow → dawn::Surface и т.д.) |
| Dawn (WebGPU) | Провайдер пакета поддерживает ANDROID: бэкенды **Vulkan + OpenGLES**; prebuilt `dawn-android-aarch64.tar.gz` (encounter/dawn releases) с костылём `_aurora_dawn_fix_android_link_interface` (liblog → `$<LINK_ONLY:log>`). **android-x86_64 prebuilt НЕТ** → только `vendor` (сборка из исходников) либо из репозитория |
| nod (чтение образа) | prebuilt только win-x86_64 / linux-x86_64 / mac-arm64 → **Android: только vendor** (Rust + Corrosion, NDK Rust target). Альтернатива: экспорт `game/` на ПК и не тащить nod на устройство вовсе |
| SDL3 | `provider=vendor` из `lib/SDL` (вне git, скачивается отдельно); SDL3 штатно поддерживает Android |
| Лаунчер в APK | создан и работает (stub APK): кнопка «Загрузить образ диска (ISO/RVZ)…», системный пикэр, persistable URI — фундамент для экрана установки |

## 2. Что НЕ сделано / не существует

1. **`ppc/` отсутствует** → никакой Android-сборки с игрой невозможна без владельца
   дампа (генерация локальная). CI видит только stub/host-инструменты.
2. **AVX2/x86-64-only** зашито только как *флаг компиляции* (`-mavx2`), а не как
   intrinsics: `ppc_context.h` использует `__builtin_*` и `PPC_FMADD`-подобные макросы
   (`intrin.h` только под MSVC). Сборка ppc/ под другой ABI **теоретически** возможна,
   но не проверена — это и есть Phase 2.
3. Слой Android-специфики платформы (пути приложения, SAF, lifecycle SDL) частично
   покрыт ветками POSIX + SDL, но **не проверялся**. `platform_posix.cpp` — рабочий
   кандидат (пути: `SDL_GetPrefPath("RecompHeroes", "SonicHeroes")` вместо `$HOME/.local/share`).
4. **Установка игры в приложении**: два варианта — (v1) `game/` готовится на ПК и
   копируется (`adb push` / ручной импорт) — быстро, без nod на устройстве;
   (v2) nod vendor под Android → экспорт прямо по выбору файла (как ПК-инсталлер) —
   красиво, но Rust-кросс-компиляция NDK в CI не проверена.
5. **Упаковка**: SDLActivity/NativeActivity, `android:hasCode`, large-assets
   (`game/` ≈ 1.3 ГБ) — sideload/OBB/Play Asset Delivery; запрос READ для больших
   файлов (SAF предпочтительнее); 16 КБ page size (Play, NDK r27 — у нас уже r27).
6. **Тестирование**: эмулятор x86_64 (AVX2 в AVD обычно ОТСУТСТВУЕТ → падения по
   `vfmadd*`), arm64 AVD (медленно, без GPU), реальное устройство с Vulkan —
   обязательный конечный этап.

## 3. Выбор ABI (решение №1, нужно от владельца)

| | Вариант A: `x86_64` | Вариант B: `arm64-v8a` |
|---|---|---|
| ppc/ компиляция | Как есть, флаги уже отлажены | Не проверена (Phase 2-спайк) |
| Dawn | Нет prebuilt → сборка из исходников в CI (тяжёлая, 5–15 мин + кэш sccache/ccache) | **Prebuilt есть** (encounter/dawn, Vulkan+OpenGLES) — минимум трения |
| Устройства | Эмуляторы/Chromebook x86_64 (редкие) | Практически все реальные телефоны |
| Аудитория | Технические пользователи | Основная |
| Запуск в AVD | AVX2 часто отсутствует → риск непредсказуемых падений | ARM AVD стабильнее, но медленный без GPU |

**Рекомендация**: двигаться двумя дорожками — A как «быструю проверку CMake/NDK»,
B как целевой ABI для реальных устройств; решение A/B окончательно после Phase 2
(спайк компиляции ppc/ под arm64). Если сил только на одну дорожку — **B**.

## 4. Фазы и критерии приёмки

**Phase 1 — Toolchain smoke (сделано в ветке `arena/90c10965-recompheroes`)**
- `runtime/src/platform_android.cpp` — Android-вариант платформенного слоя (bionic ≠ glibc:
  пути через `SDL_GetPrefPath("RecompHeroes", "Sonic Heroes")`, Shift-JIS FST имена через
  `SDL_iconv_open`, остальное — POSIX как на Linux). Плюс stub-заглушки `RunInstaller` /
  `UpdateWindow` / `EnsureLinuxShortcuts` (импорт образа и апдейтер — Phase 4).
- Корневой `CMakeLists.txt`: `ANDROID`-ветка платформенных исходников, защита `-mavx2`
  только для x86_64, новая цель `sh_runtime` (статическая библиотека; компиляция всего
  runtime под NDK — реальная проверка, а не Фаза-на-бумаге). Сборка игры по-прежнему
  только с `SH_PPC_DIR`.
- CI: новый workflow `.github/workflows/android-port.yml` (`aurora-android-smoke`,
  push/PR) — скачивает SDL 3.2.16, конфигурирует корневой CMake под NDK arm64-v8a и
  собирает `sh_runtime`. Сборка stub APK (`build-apk.yml`) остаётся как была.
- Критерий: job `Runtime smoke (Android arm64-v8a)` зелёная.

**Phase 2 — ABI spike (нужен локальный ppc/ владельца)**
- Скомпилировать `ppc/ppc_recomp.*.cpp` под x86_64 и/или arm64; убрать/заменить
  `-mavx2 -mfma` под Android при необходимости (или условно включать).
- Фиксы в `runtime/include/ppc_context.h` / `ppc_math.h` (ожидаем минимум).
- Критерий: цель `sh_ppc` собирается под ABI (локально; ppc/ не в git).

**Phase 3 — Platform Android**
- `platform_android.cpp` (или расширение posix): пути через SDL (`SDL_GetPrefPath`),
  `ErrorBox` → SDL (уже есть), crash-handler SIGSEGV/SIGBUS/SIGILL/SIGFPE → лог +
  tombstone в файл; `TimerResolution1ms` — no-op; `Args` — через SDL args.
- `hd_font`, GDI+-зависимости — GDI+ уже отрезан в POSIX-ветке; остаётся
  `stb_truetype`-замена HD-шрифта (как на Linux, там это "Пенdiente", можно отложить).
- Критерий: `sh_runtime` (runtime без `ppc/`) собирается под Android как статическая
  lib в CI.

**Phase 4 — Упаковка и экран установки**
- Android full-build через `externalNativeBuild` на корневой CMakeLists
  (вместо/дополнение к текущему stub-only), SDLActivity, `app/build.gradle` — новый
  модуль или ABI bump; APK tar > лимитов → `game/` НЕ в APK.
- Экран импорта (как `installer_posix`): SAF-пикэр → `ExportDisc` (v1: если nod
  vendor не взлетел — инструкция «экспорт на ПК + adb/push»); после экспорта
  `game/` живёт в private storage приложения, ISO после экспорта не нужен.
- Критерий: APK ставится на эмулятор/устройство, лаунчер и экран установки работают,
  нативные библиотеки грузятся, при отсутствии `game/` — корректное сообщение.

**Phase 5 — Реальная игра (устройство с GPU)**
- intro → menus → stage03, ровно 30+ fps на среднем arm64-устройстве, без падений
  за 10-минутную сессию; тепловой режим; память (резервация 4 ГБ — проверить
  `android:largeHeap`/per-app memory).
- Критерий: геймплей воспроизводим end-to-end на устройстве.

## 5. Риски и честные неизвестные

1. **`ppc/` нет** → фазы 2–5 заблокированы без владельца дампа. Это сознательное
   ограничение репозитория.
2. AVD без AVX2 → вариант A на эмуляторе может просто не завестись без ослабления
   флагов; arm64 val AVD медленный.
3. Dawn vendor build (x86_64) в CI — 5–15 мин и ~5–10 ГБ кэша; без sccache/ccache
   больно; сейчас prebuilt есть только для arm64.
4. nod vendor (Rust/Corrosion) под NDK — встречается редко; запасной путь v1
   (экспорт на ПК, `adb push`) документирован и не требует nod на устройстве.
5. 16 КБ страницы: NDK r27 генерирует 16 КБ-выровненные ELF (Play requirement);
   prebuilt Dawn может быть не выровнен — для sideload неважно, для Play потребует
   пересборки Dawn.
6. Времена сборки: sh_ppc ≈ 10 мин на 2 ядрах (Linux данные) — держать отдельной
   job с увеличенным timeout, не блокировать критический путь stub-CI.

## 6. Немедленные следующие шаги

1. **Владелец выбирает ABI** (A: x86_64 / B: arm64-v8a / «оба») — по §4.
2. Phase 1 по выбранному ABI: ветка `ANDROID` в корневом `CMakeLists.txt` рядом с
   Linux-веткой; новая job `aurora-android-smoke` (cmake configure + build
   `aurora::core aurora::dvd`) в `.github/workflows/build-apk.yml` или отдельный workflow.
3. Когда у владельца появится `ppc/` (после локальной рекомпиляции) — Phase 2.

> Правовая преамбула неизменна: образ игры и `ppc/` живут только у владельца,
> публичный pipeline stub/tools-only; Android-интеграция не меняет этого.
