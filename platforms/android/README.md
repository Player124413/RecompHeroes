# Android APK — RecompHeroes (stub и полноценный движок)

Этот модуль собирает Android-приложение RecompHeroes в двух режимах. Режим
выбирается автоматически по наличию сгенерированного локально `ppc/`
(`<repo>/ppc/ppc_config.h`) либо явно флагом `-PSH_MODE=engine|stub|auto`.

| | STUB (по умолчанию в чистом клоне и публичном CI) | ENGINE (твой дамп) |
|---|---|---|
| ABI | x86_64 | arm64-v8a |
| Нативная библиотека | `libheroes_stub.so` (JNI-мост, экран-заглушка) | `libmain.so` — весь движок (SDL3 + aurora/Dawn + рекомпилированный код) |
| Код игры | нет | `ppc/` (HeroesRecomp, генерируется локально, в git не хранится) |
| Точка входа | `MainActivity` (launcher + пикэр ISO) | `MainActivity` → `SDLActivity` → `SDL_main()` |
| Назначение | доказать конвейер Gradle → NDK → подпись → тесты | игра |

`applicationId` в обоих режимах: `com.recompheroes.sonic` — ENGINE APK
ставится поверх stub'а (та же debug-подпись).

## ENGINE-режим

Что происходит:

1. Корневой `CMakeLists.txt` собирается под NDK (arm64-v8a) через
   `externalNativeBuild`; цель `main` (SHARED) = `SH_RUNTIME_SOURCES` +
   `sh_ppc` (рекомпилированный код из `-DSH_PPC_DIR`) + `sh_disc` отсутствует на
   Android (nod нет под arm64 — экспорт `game/` делается на ПК).
2. `aurora` находит Dawn по prebuilt-пакету `android-aarch64`
   (Vulkan + OpenGL ES); SDL3 — vendor-сборка, статически в `libmain.so`;
   `libSDL3.so` в APK нет (поэтому `MainActivity.getLibraries()` возвращает
   только `["main"]`).
3. Java: `src/engineMain/MainActivity.java` + Java-исходники SDLActivity из
   `lib/SDL/android-project/app/src/main/java` (vendored SDL3, клонируется
   отдельно, как на десктопе).

Требования на машине: JDK 17, Android SDK (platform-34, build-tools 34.0.0),
NDK `27.3.13750724` (зафиксирован в `app/build.gradle`), SDK CMake 3.31.5,
Gradle 8.9, `lib/SDL` (`git clone --depth 1 --branch release-3.4.4 https://github.com/libsdl-org/SDL lib/SDL`),
`ppc/` (рекомпиляция из ТВОЕГО образа — см. `docs/android_local_build.md`).

Память: движок резервирует 4 ГБ адресного пространства (lazy commit); на части
устройств пригодно иметь `largeHeap` — при необходимости добавим.

## Как собрать и запустить (кратко; детали — docs/android_local_build.md)

```bash
./tools/build-android-local.sh /path/to/Sonic\ Heroes.rvz   # хеш + проверка ppc/ + APK
./tools/android-install.sh                                   # adb install + push game/
adb logcat -s SDL SonicHeroes
```

Если `game/` не запушена в `files/` приложения — при старте покажется попап с
точными adb-командами, затем приложение закроется.

## STUB-режим и публичный CI

`.github/workflows/build-apk.yml` и `.github/workflows/android-port.yml`
намеренно работают со STUB и без игры: образ и `ppc/` в публичный CI не попадают
никогда. `android-port.yml` дополнительно проверяет, что весь runtime слой
**компилируется** под NDK (arm64-v8a) — с CI-фикстурами `tools/ci_fixtures/ppc/`
(не игровые данные, заглушки констант/символов).

## Что делает CI (`APK`)

1. **smoke-stub** — собирает нативный стаб обычным десктопным CMake/gcc и
   прогоняет self-test (`heroes_stub_test`).
2. **apk** — JDK 17 + предустановленный Android SDK, `app-debug.apk`
   через Gradle 8.9 / AGP 8.5.2, юнит-тесты (`:app:testDebugUnitTest`),
   проверка APK (`aapt2 dump badging`, наличие `.so`, `apksigner verify`,
   `zipalign -c`). Артефакт `sonic-heroes-stub-debug-apk`.

## Известные ограничения

- In-app импорт образа (SAF → экспорт на устройстве) не портирован — экспорт
  `game/` делается на ПК (`tools/shexport`), затем `adb push` (см. скрипты выше).
- x86_64-ABI движка не существует (по Dawn prebuilt нет; см. docs/android_port_plan.md) —
  только arm64-v8a.
- Release-подписи нет намеренно (keystore хранится вне репозитория).
- Android 15+ на устройствах с 16 KB page size может потребовать отдельной
  пересборки prebuilt Dawn с `-Wl,--max-page-size=16384`; с флагом сборка сейчас
  не проходит (линковщик отклоняет prebuilt-архив), поэтому APK нацелен на
  устройства с 4 KB страницами.
- `SH_BOREALIS`/`SH_BOREALIS_UI` в APK не входят.
- Первый запуск может быть медленным: Dawn компилирует pipeline cache в files/PipelineCache*.
