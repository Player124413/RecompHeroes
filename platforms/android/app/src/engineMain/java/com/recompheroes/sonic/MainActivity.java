package com.recompheroes.sonic;

import org.libsdl.app.SDLActivity;

/**
 * The real game. SDL3 drives the surface, input, audio and the native thread;
 * the native entry point is SDL_main() in libmain.so, which is built from the
 * repository root CMakeLists.txt with -DSH_PPC_DIR=<recompiled ppc/ tree>
 * (see docs/android_local_build.md). ppc/ is generated on the owner's machine
 * from their own disc and never committed.
 *
 * The engine reads its data from the app's private files directory
 * (files/game/sys/main.dol …). Export game/ on a PC and adb-push it there;
 * without it the runtime shows a popup with the exact commands and exits.
 */
public class MainActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        // SDL3 is linked statically into libmain.so (aurora SDL provider=vendor,
        // linkage=static, same as the desktop targets), so there is no libSDL3.so
        // to load. SDL's own Java classes (org.libsdl.app.*) come from the
        // vendored SDL copy, wired into the source set by app/build.gradle.
        return new String[] { "main" };
    }
}
