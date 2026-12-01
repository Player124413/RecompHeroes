# Capa PC estilo Nookery (borealis) — en curso

Objetivo: dar a RecompHeroes la capa PC de Nookery (lanzador/ajustes RmlUi + servicios no-UI)
adaptada al Sonic Heroes recompilado. Se activa con `-DSH_BOREALIS=ON` (preset `borealis` en
`CMakePresets.json`). Con el flag apagado, el build clásico no cambia nada.

Referencia de diseño: el repo **Nookery** (pc/ del fork de aurora + borealis). Todo lo de `pc/`
está adaptado de `pc/` de Nookery (namespaces `acgc` → `heroes`).

## Árbol

- `extern/borealis` — submódulo git (`encounter/borealis` @ `8e9427f`), declarado en
  `.gitmodules`. Solo se compilan los módulos no-UI (config, data, disc, cli, log, update,
  file_select, crash, io, http, task); `BOREALIS_ENABLE_UI=OFF` (ver "UI RmlUi" más abajo).
- `pc/include/heroes/*.hpp`, `pc/src/*.cpp` — la capa PC en sí.
- `pc/res/` — recursos (fuentes Nunito/Material Symbols, idiomas en/ru, RCSS del lanzador).
- `tools/disc_hash.cpp` — imprime el XXH3-128 de una imagen de disco (para `AcceptedDiscs`).
- `tools/harness/` — chequeo end-to-end sin GPU ni nod (ver "Verificación").
- `runtime/src/main.cpp` — bloque `HEROES_HAS_BOREALIS` (CLI, carpeta de datos, log, `--disc`,
  importación del INI legado, `--cvar`, `observe_runtime_settings`) y el bloque gated
  `HEROES_HAS_BOREALIS_UI` (prelaunch).
- `runtime/src/settings.cpp` — `SettingsSave()` también llama a `heroes::commit_runtime_settings()`
  (el menú de pausa persiste en config.json).

> **Nota sobre submódulos:** usar `git submodule update --init` en clones nuevos. `.gitmodules`
> y el gitlink `extern/borealis` deben commitearse juntos.

## Compilar (máquina real)

Windows (MSVC o clang-cl), como siempre pero con el flag:

```
cmake --preset borealis
cmake --build build/borealis --target SonicHeroes disc_hash
```

Linux: igual que en `docs/linux_port.md` (misma lista de paquetes), añadiendo `SH_BOREALIS=ON`.
Dawn y nod se resuelven con los proveedores de aurora (descarga preconstruida o compilación).
En este sandbox ambos son inalcanzables (ver "Verificación"), así que el build completo no se
ha probado aquí.

## Carpeta de datos

Layout (raíz = carpeta de datos activa):

- `config.json` — ajustes tipados (borealis::config). Con `SH_BOREALIS` es **autoritativo**.
- `SonicHeroes.ini` — el INI legado; se importa una vez y se conserva como referencia.
- `saves/` — memory cards (`MemoryCardA.raw`, ...). `mods/` — packs de texturas/archivos.
- `texture_pack/` — alias legado de `mods/` (compatibilidad con packs de Dolphin).
- `logs/` — logs de `borealis::log` (carpeta de caché).
- `game/` — el disco exportado; solo vive en la carpeta de datos en modo portable
  (Windows junto al exe; el exportador ya lo usa).

Carpeta por defecto: en Windows, la del ejecutable (portable); en Linux/macOS, la de las
preferencias SDL (`~/.local/share/Sonic Heroes`, `~/Library/Application Support/Sonic Heroes`).
`--user-dir <ruta>` la sobrescribe (tests, portable alternativo). También hay soporte de ruta
personalizada persistente (`set_custom_data_path`) que requiere reinicio.

Si existe una carpeta de datos legada anterior al rediseño (appName "Sonic Heroes"), los
directorios `saves/mods/texture_pack/game`, los `.gci` y los ficheros `config.json` /
`SonicHeroes.ini` / logs se migran automáticamente; si la migración queda incompleta se
reintenta en el siguiente arranque (ver `migration_rules()` en `pc/src/heroes_data.cpp`).

## config.json ↔ g_settings

Son dos vistas de los mismos ajustes: el juego recompilado usa `sh::g_settings` (INI semántico),
la capa nueva usa el `Registry` tipado. Con `SH_BOREALIS`:

1. **Arranque:** `heroes::load_settings(userDir, legacyCandidates)` — si falta `config.json`,
   importa las claves conocidas de `SonicHeroes.ini` (exe y cwd) y crea el JSON.
2. **config → juego:** `apply_settings_bridge()` vuelca el Registry a `g_settings`
   (idioma, volúmenes, vol, msaa, anisotropía, `mods`, ...) y exporta `SH_DIRECTINPUT` en Windows.
3. **En vivo:** `observe_runtime_settings()` conecta `on_change` de **cada** var al bridge, más
   `windowMode` → `aurora_set_fullscreen`, `vsync` → `aurora_enable_vsync`, y
   `windowWidth/Height` → marca pendiente (`SettingsApplyRenderer()` en el siguiente frame;
   el fork no exporta `aurora::window::set_window_size`).
4. **Juego → config:** `commit_runtime_settings()` copia `g_settings` al Registry y guarda.
   Lo invoca `SettingsSave()` (menú de pausa) y `--cvar`/`--framelimit` al arrancar.
5. **Inicialización de render:** `SettingsApplyRenderer()` se sigue llamando donde toca; los
   backends disponibles salen de `aurora_get_available_backends()` (expuesto en
   `heroes/settings.hpp`).

`--framelimit N` → `video.maxFrameRate` (`0` = sin tope, semántica Nookery).
`--cvar clave=valor` → `Registry::apply_overrides` (admite varias).

## Verificación de disco

Catálogo (`pc/src/heroes_disc.cpp`): **NTSC-U `G9SE8P`** (disco 0, rev 0) es la única
aceptada. `G9SEP` (PAL) se reconoce y reporta `WrongVersion` (distinto código; este
recompilado no lo soporta) — **TODO: confirmar contra un dump real y añadir JP si procede.**

- `inspect()` — solo cabecera (game ID, título, nº de disco, revisión). Rápida, sin hash.
- `verify()` — XXH3-128 sobre el disco reconstruido, con progreso/cancelación
  (`VerificationStatus` = `borealis::disc::Progress`); pensada para un hilo trabajador.
- **El hash esperado es un PLACEHOLDER** (`0000...0000`): hoy toda imagen reporta
  `HashMismatch`. Es deliberado — `HashMismatch` permite lanzar con aviso (igual que
  Nookery) y el SHA-1 de `main.dol` + RELs tras el exportador
  (`tools/shexport.cpp` / instaladores) sigue siendo la puerta autoritativa.
- **Para rellenarlo:** compilar el target `disc_hash` (se genera con `SH_BOREALIS=ON` cuando
  nod está disponible) y ejecutar:
  ```
  disc_hash "path/to/Sonic Heroes (USA).rvz"
  ```
  Pegar el valor de 32 hex en `pc/src/heroes_disc.cpp` (`AcceptedDiscs[].expectedHash`,
  vía `borealis::disc::parse_xxh3_128`).
- `--disc <imagen>` — verifica y sale con código 0/1, imprimiendo el resultado
  (útil para usuarios que quieren comprobar su volcado sin arrancar el juego).

## UI RmlUi (SH_BOREALIS_UI) — desactivada

El lanzador y la pantalla de ajustes RmlUi (`pc/src/ui/*`, `pc/res/*`) están adaptados de
Nookery pero **no compilan**: necesitan las APIs de pad/input/window del aurora *nuevo*
(`aurora::window::get_sdl_window`, eventos de input, etc.), y el fork vendorizado en
`lib/GXRuntime/graphics/aurora` todavía no las tiene. Por eso `SH_BOREALIS_UI=OFF` por
defecto y `pc/src/ui/` queda fuera de `heroes_pc`.

Cuando el fork se actualice: activar `SH_BOREALIS_UI=ON`, cablear el hook per-frame del
menú de pausa en el renderer (hoy no existe) y probar el lanzador en una GPU real. El prelaunch
("Play"/"Verificar"/"Salir") ya está escrito en `runtime/src/main.cpp` tras
`HEROES_HAS_BOREALIS_UI`.

## Red (updater/Discord/Sentry)

Hay dos updaters:

1. **Built-in** (`runtime/src/updater.cpp`, siempre compilado): al arrancar, si
   `g_settings.update_check` (config `backend.checkForUpdates`) y no está `SH_NO_UPDATE`,
   consulta `api.github.com/repos/projectarchangelrecomped/RecompHeroes/releases/latest`
   con `curl`, compara versiones, descarga y aplica el asset de la plataforma. El
   "no preguntar de nuevo" pone `update_check=false` y se persiste en config.json vía
   `SettingsSave()` → `commit_runtime_settings()` (con `SH_BOREALIS`).
2. **borealis::update** (`borealis::update::check_latest_github_release`, módulo no-UI de
   borealis): lo usa el prelaunch RmlUi (`pc/src/ui/prelaunch.cpp`, `SH_BOREALIS_UI`, des
   activado). Resuelve el repo desde `AppInfo` (`pc/include/heroes/app_info.hpp`), que
   apunta a **projectarchangelrecomped/RecompHeroes** — el repo con releases (comprobado
   2026-12-01; `Player124413/RecompHeroes` no tiene releases). Mantener ambos en sync.

Sin libcurl+OpenSSL el módulo de red cae a `no_backend` con un aviso — no es fatal.
Discord y Sentry están desactivados (`BOREALIS_ENABLE_DISCORD/SENTRY=OFF`).

## Crash handler

`borealis::crash` instala un manejador que vuelca el crash (dirección, módulo, build-id,
backtrace) a stderr y al log: SIGSEGV/SIGBUS/SIGILL/SIGFPE/SIGABRT en Linux/macOS;
`SetUnhandledExceptionFilter` en Windows. Encadena con el manejador previo del runtime.

## Verificación (sandbox, 2026-12-01)

El build completo de `SonicHeroes` no ha sido posible en el sandbox:

- **Dawn**: el proveedor de aurora descarga de Google Source / releases — no accesible desde aquí.
- **nod**: requiere Rust (ausente) o el paquete preconstruido (release assets — bloqueados).

En su lugar se verificó la capa PC de extremo a extremo con `tools/harness/`:

- SDL3 3.4.4 compilado estático (`SDL_UNIX_CONSOLE_BUILD=ON`) e instalado en un prefix temporal.
- aurora sustituida por targets INTERFACE con las headers del fork; nod sustituido por
  `tools/harness/nod_stub.c` (FFI funcional para ISOs de GameCube en crudo; particiones no
  soportadas, no necesarias para verify/inspect). `<nod.h>` va vendorizado en
  `tools/harness/` (MIT/Apache-2.0, nod v2.0.0-alpha.10).
- `heroes_pc` compila con exactamente las mismas fuentes y flags que el bloque `SH_BOREALIS`
  real; `borealis` compila real con los módulos no-UI.

Resultado: **HARNESS PASS** (23 chequeos): parseo CLI, creación de carpeta de datos,
creación/guardado/recarga de `config.json`, puente config→`g_settings` (msaa/volumen/mods,
con ida y vuelta `commit_runtime_settings`), importación INI→JSON, inspect/verify sobre un
ISO GCN sintético (`G9SE8P`), `HashMismatch` con el placeholder, éxito con el hash correcto,
`UnknownGame`, lanzamiento permitido con mismatch.

Además, `tools/disc_hash.cpp` se probó contra el mismo ISO sintético (linkeado con el stub
de nod): imprime `game_id=G9SE8P disc=0 rev=0`, `logical size=1048576` y el
`b086e2667bc3accc5bb4d71ec0be609e`, que coincide exactamente con
`XXH3_128bits(<fichero>)` y con `borealis::disc::parse_xxh3_128(...)` →
`borealis::disc::verify()` reporta Success. El flujo para rellenar `AcceptedDiscs`
(build → run → pegar valor) queda verificado de punta a punta en cuanto nod esté disponible.

Reproducir:

```
cmake -S tools/harness -B build-harness -G Ninja \
      -DCMAKE_PREFIX_PATH=<prefix-sdl3> \
      [-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=<json-src> ...]
cmake --build build-harness
build-harness/harness_check
```

(`nlohmann_json` se baja de las releases de GitHub — `objects.githubusercontent.com`; si tu
entorno la bloquea como aquí, pasa `FETCHCONTENT_SOURCE_DIR_*` con fuentes locales. El resto de
deps de borealis baja de codeload/GitHub y funciona.)

El harness **no** ejercita: arranque del juego, renderer, instalador, audio ni red.

## Pendiente (orden sugerido)

1. Probar `cmake --preset borealis` en una máquina real (Dawn + nod disponibles).
2. `disc_hash` con un volcado real → rellenar `AcceptedDiscs` → confirmar `--disc` OK.
3. Confirmar el ID PAL (`G9SEP`) y, si procede, JP.
4. Actualizar el fork aurora (pad/input/window) → activar `SH_BOREALIS_UI` → hook per-frame
   del menú de pausa en el renderer → probar lanzador/ajustes.
5. Empaquetado/AppImage con la nueva capa (ver `tools/package-*.{sh,ps1}`).
