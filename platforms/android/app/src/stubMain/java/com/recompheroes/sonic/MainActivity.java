package com.recompheroes.sonic;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Launcher shell. Shows the stub status and lets the user attach their own disc
 * image (ISO/RVZ/…) via the system file picker — the exact flow the real game
 * launcher will use at runtime.
 *
 * The disc image NEVER leaves the device: the picker grants read access to the
 * chosen file only, the URI is remembered with a persistable permission, and
 * nothing is uploaded anywhere. When the engine lands, it opens this URI
 * directly. This is also why CI builds a stub APK: the game data is
 * supplied by the player, never by the repository.
 */
public class MainActivity extends Activity {

    private static final String TAG = "SonicHeroes";
    private static final int REQ_PICK_DISC = 1001;
    private static final String PREFS = "disc";
    private static final String KEY_URI = "uri";
    private static final String KEY_NAME = "name";
    private static final String KEY_SIZE = "size";

    private TextView discLine;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        boolean nativeAvailable = NativeBridge.isNativeAvailable();
        String nativeStatus = null;
        if (nativeAvailable) {
            try {
                nativeStatus = NativeBridge.nativeStatus();
            } catch (UnsatisfiedLinkError e) {
                // Keep the app usable even if the native entry point is missing.
                nativeAvailable = false;
                Log.w(TAG, "nativeStatus() failed", e);
            }
        } else {
            Log.w(TAG, "heroes_stub native library is not loaded; showing stub screen");
        }

        TextView title = new TextView(this);
        title.setText("Sonic Heroes");
        title.setTextColor(Color.WHITE);
        title.setTextSize(28f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setGravity(Gravity.CENTER_HORIZONTAL);

        TextView body = new TextView(this);
        body.setText(StubStatus.statusLine(nativeAvailable, nativeStatus));
        body.setTextColor(Color.LTGRAY);
        body.setTextSize(14f);
        body.setTypeface(Typeface.MONOSPACE);
        body.setGravity(Gravity.CENTER);
        body.setPadding(48, 32, 48, 16);

        discLine = new TextView(this);
        discLine.setTextColor(Color.parseColor("#7FDBFF"));
        discLine.setTextSize(13f);
        discLine.setTypeface(Typeface.MONOSPACE);
        discLine.setGravity(Gravity.CENTER);
        discLine.setPadding(48, 0, 48, 16);

        Button pick = new Button(this);
        pick.setText("Загрузить образ диска (ISO/RVZ)…");
        pick.setOnClickListener(v -> pickDisc());

        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setBackgroundColor(Color.parseColor("#101820"));
        layout.addView(title);
        layout.addView(body);
        layout.addView(discLine);
        layout.addView(pick);

        setContentView(layout);
        refreshDiscLine();
    }

    /** Shows which image (if any) is attached, from persisted state. */
    private void refreshDiscLine() {
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        String name = prefs.getString(KEY_NAME, null);
        long size = prefs.getLong(KEY_SIZE, -1);
        if (name == null) {
            discLine.setText("Образ диска не загружен.");
        } else if (size >= 0) {
            discLine.setText("Образ диска: " + name + " (" + (size / (1024L * 1024L)) + " МБ)");
        } else {
            discLine.setText("Образ диска: " + name);
        }
    }

    /** Opens the system document picker so the player selects their own disc image. */
    private void pickDisc() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        // Disc images have no reliable MIME type; let the user pick any file.
        intent.setType("*/*");
        try {
            startActivityForResult(intent, REQ_PICK_DISC);
        } catch (ActivityNotFoundException e) {
            discLine.setText("Системный пикэр файлов недоступен на этом устройстве.");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_DISC || resultCode != RESULT_OK || data == null) {
            return;
        }
        Uri uri = data.getData();
        if (uri == null) {
            return;
        }
        // Keep read access across reboots so the engine can re-open the image later.
        try {
            getContentResolver().takePersistableUriPermission(uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "persistable read permission not granted", e);
        }

        String name = "disc image";
        long size = -1;
        try (Cursor c = getContentResolver().query(uri,
                new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE},
                null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int nameIdx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                int sizeIdx = c.getColumnIndex(OpenableColumns.SIZE);
                if (nameIdx >= 0 && !c.isNull(nameIdx)) {
                    name = c.getString(nameIdx);
                }
                if (sizeIdx >= 0 && !c.isNull(sizeIdx)) {
                    size = c.getLong(sizeIdx);
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "cannot query picked disc image", e);
        }

        getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putString(KEY_URI, uri.toString())
                .putString(KEY_NAME, name)
                .putLong(KEY_SIZE, size)
                .apply();
        Log.i(TAG, "disc image selected: " + name + " (size=" + size + " bytes)");
        refreshDiscLine();
    }
}
