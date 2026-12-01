package com.recompheroes.sonic;

/**
 * Pure, framework-free stub logic — deliberately free of android.* types so the
 * logic can be unit-tested on the JVM (see StubStatusTest).
 */
final class StubStatus {

    /** NTSC-U GameCube disc this recompilation targets. */
    static final String GAME_ID = "G9SE8P";

    static final String BUILD_TAG = "0.1.0-stub";

    private StubStatus() {
        // utility class
    }

    /** Human-readable description of what this build is. */
    static String appDescription() {
        return "Sonic Heroes Recomp - Android stub build (native game not linked yet)";
    }

    /** One-line status shown in the UI and checked by the APK smoke steps in CI. */
    static String statusLine(boolean nativeAvailable, String nativeValue) {
        String nativePart = nativeAvailable && nativeValue != null
                ? nativeValue
                : "native stub NOT loaded";
        return appDescription() + " | game_id=" + GAME_ID + " | build=" + BUILD_TAG + " | " + nativePart;
    }
}
