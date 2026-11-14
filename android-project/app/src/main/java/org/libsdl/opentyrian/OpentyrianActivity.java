
package org.libsdl.opentyrian;

import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.IOException;

public class OpentyrianActivity extends SDLActivity
{
    private static final String TAG = "OpentyrianActivity";

    @Override
    protected String[] getArguments() {
        locatePack();
        if (getIntent().getBooleanExtra("profile", false)) {
            nativeSetenv("OPENTYRIAN_PROFILE", "1");
        }
        if (BuildConfig.DEV_HARNESS && (getIntent().hasExtra("demo") || getIntent().hasExtra("scene") || getIntent().hasExtra("input") || getIntent().hasExtra("menu_test"))) {
            String[] keys = {"seed", "demo", "fast", "frames", "dump", "dump_frames", "golden", "golden_classic", "golden_crop", "no_overlays", "scene", "render_stall_ms", "replay_stall_ms", "force_history", "pacing_trace", "input", "record_input", "skip_seed", "view_trace", "perf_trace", "perf_seconds", "perf_cheat", "profile_ops", "texture_upload", "palette_test", "kernel_test", "raster_test", "raster_scale", "raster_scalar", "window", "menu_test"};
            for (String key : keys) {
                String value = getIntent().getStringExtra(key);
                if (value != null) {
                    nativeSetenv("OPENTYRIAN_" + key.toUpperCase(java.util.Locale.ROOT), value);
                }
            }
            File replay = getIntent().hasExtra("config_dir") ? new File(getIntent().getStringExtra("config_dir")) : new File(getFilesDir(), "replay-config");
            replay.mkdirs();
            nativeSetenv("OPENTYRIAN_CONFIG_DIR", replay.getAbsolutePath());
            String view = getIntent().getStringExtra("view_arg");
            return view == null ? new String[] {"--no-xmas", "--no-sound", "--no-joystick"} :
                new String[] {"--no-xmas", "--no-sound", "--no-joystick", view};
        }
        return new String[0];
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new OpentyrianSurface(context);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // The game maps tyrian2046.pak inside the APK; files/data is an earlier version's extracted copy.
        deleteTree(new File(getFilesDir(), "data"));
        File saveDir = new File(getFilesDir(), "save");
        if (!saveDir.isDirectory() && !saveDir.mkdirs()) {
            Log.e(TAG, "Cannot create " + saveDir);
        }
        super.onCreate(savedInstanceState);
    }

    // The pack is a stored (uncompressed) asset: the engine maps its byte range of the APK file.
    private void locatePack() {
        try (AssetFileDescriptor pack = getAssets().openFd("tyrian2046.pak")) {
            nativeSetenv("OPENTYRIAN_PACK", getApplicationInfo().sourceDir);
            nativeSetenv("OPENTYRIAN_PACK_RANGE", pack.getStartOffset() + ":" + pack.getLength());
        } catch (IOException e) {
            Log.e(TAG, "The APK holds no stored tyrian2046.pak", e);
        }
    }

    private static void deleteTree(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteTree(child);
            }
        }
        if (file.exists() && !file.delete()) {
            Log.w(TAG, "Cannot delete " + file);
        }
    }
}
