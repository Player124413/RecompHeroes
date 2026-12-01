# Android APK (stub) — RecompHeroes

Этот каталог — заготовка Android-приложения для RecompHeroes и CI-воркфлоу,
который собирает APK на каждый push в `main`: `.github/workflows/build-apk.yml`.

## Что это такое и чего это НЕ делает (на данный момент)

Статическая рекомпиляция игры (`ppc/`) генерируется из **вашего** диска и **не**
хранится в репозитории (см. `.gitignore`). Поэтому APK сейчас содержит **нативный
стаб** (`app/src/main/cpp/`): точку входа `jni_bridge.cpp` и логику `heroes_stub.cpp`.
Смысл стаба — доказать, что конвейер упаковки работает от начала до конца:

нативный билд → APK → проверка подписи/zipalign/badging → юнит-тесты → артефакт.

Экран приложения — заглушка («Sonic Heroes — Android stub build»). Игра в APK **не** входит.

## Что делает CI (`APK`)

1. **smoke-stub** — собирает нативный стаб обычным десктопным CMake/gcc и прогоняет
   self-test (`heroes_stub_test`). Без Android SDK, быстрый.
2. **apk** — ставит JDK 17 + находит предустановленный Android SDK (platform-34,
   build-tools 34.0.0, NDK 27.3.13750724 — как на образе runner `ubuntu-24.04`;
   `ndkVersion` зафиксирован в `app/build.gradle`), собирает `app-debug.apk`
   через Gradle 8.9 / AGP 8.5.2 (CMake 3.31.5 из SDK), прогоняет
   юнит-тесты (`:app:testDebugUnitTest`, JUnit4) и проверяет APK:
   - `aapt2 dump badging` (package `com.recompheroes.sonic`, versionName, sdkVersion),
   - наличие `lib/x86_64/libheroes_stub.so` внутри APK,
   - `apksigner verify` (debug-подпись),
   - `zipalign -c`.
   Готовый APK выкладывается как артефакт `sonic-heroes-stub-debug-apk` (14 дней).

ABI — только **x86_64**: рекомпиляция сейчас x86-64-only (см. `CMakePresets.json`).
arm64-вариант — отдельный шаблон на будущее.

## Сборка локально

Требуется: JDK 17, Android SDK (platform-34, build-tools 34.0.0, NDK 27.3.13750724,
CMake 3.31.5 из SDK), Gradle 8.9 (или Android Studio Koala+).

```
cd platforms/android
gradle :app:assembleDebug :app:testDebugUnitTest
# APK: app/build/outputs/apk/debug/app-debug.apk
```

Десктопный self-test стаба (Android SDK не нужен):

```
cmake -S platforms/android/app/src/main/cpp -B build-smoke -DCMAKE_BUILD_TYPE=Release
cmake --build build-smoke
./build-smoke/heroes_stub_test        # или build-smoke\heroes_stub_test.exe на Windows
```

## Как подставить настоящий движок

1. Собрать `ppc/` (рекомпилятор `recomp/` из образа пользователя) под Android x86_64 —
   это отдельная задача порта (см. `docs/nookery_port.md` для слоя PC).
2. Заменить `heroes_stub.cpp` реальной точкой входа/движком, сохранив сигнатуру
   `Java_com_recompheroes_sonic_NativeBridge_nativeStatus` или переписав JNI-мост.
3. `NativeBridge.isNativeAvailable()` уже корректно деградирует, если нативная библиотека
   не загрузится (экран-стаб покажется вместо падения).
4. Лаунчер уже умеет действие «Установка» (как на ПК): кнопка «Загрузить образ
   диска (ISO/RVZ)…» открывает системный пикэр, сохраняет URI с persistable-
   разрешением и показывает имя/размер файла. Целевая модель: разовый экспорт
   (`tools/shexport`-аналог внутри приложения) в каталог игры, дальше данные читаются
   оттуда, а не из ISO. Образ никуда не выгружается. См. `docs/android_local_build.md`
   о локальной сборке с реальным дампом (публичный CI намеренно stub-only).
4. Релизная подпись: в `app/build.gradle` не прописана намеренно — keystore хранится
   вне репозитория; для релизного канала добавить `signingConfig` в release-вариант и
   соответствующие secrets в CI.

## Известные ограничения

- arm64/armv7 ABI не собираются (рекомпиляция x86-64-only).
- `SH_BOREALIS`/`SH_BOREALIS_UI` (слой Nookery на borealis) в APK не входят — это
  отдельный трек (`docs/nookery_port.md`), и для Android включится позже.
- Workflow проверяет **debug** APK. Release-сборка и публикация в Play Store —
  вне текущего объёма.

## Полный Android-порт движка

Оценка объёма работ, что уже есть под Android (aurora/Dawn/SDL) и поэтапный план
(Phase 1 smoke → Phase 2 ABI spike → Phase 3 platform → Phase 4 packaging →
Phase 5 игра на устройстве) — в `docs/android_port_plan.md`.
