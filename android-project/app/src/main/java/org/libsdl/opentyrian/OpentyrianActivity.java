
package org.libsdl.opentyrian;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

public class OpentyrianActivity extends SDLActivity
{
    private static final String TAG = "OpentyrianActivity";

    // The package update time invalidates extracted assets on reinstall.
    private static final String PREFS_NAME = "tyrian_assets";
    private static final String KEY_INSTALLED_VERSION = "installed_version";

    @Override
    protected String[] getArguments() {
        if (getIntent().getBooleanExtra("profile", false)) {
            nativeSetenv("OPENTYRIAN_PROFILE", "1");
        }
        if (BuildConfig.DEV_HARNESS && (getIntent().hasExtra("demo") || getIntent().hasExtra("scene") || getIntent().hasExtra("input") || getIntent().hasExtra("menu_test"))) {
            String[] keys = {"seed", "demo", "fast", "frames", "dump", "dump_frames", "golden", "golden_classic", "golden_crop", "no_overlays", "scene", "render_stall_ms", "replay_stall_ms", "force_history", "pacing_trace", "input", "record_input", "skip_seed", "view_trace", "perf_trace", "perf_seconds", "perf_art", "perf_cheat", "profile_ops", "texture_upload", "palette_test", "kernel_test", "raster_test", "raster_scale", "raster_scalar", "window", "menu_test"};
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
        try {
            installDataFiles();
        } catch (IOException e) {
            Log.e(TAG, "Failed to install Tyrian data files", e);
        }
        super.onCreate(savedInstanceState);
    }

    // Extract bundled data on package updates and retain user saves.
    private void installDataFiles() throws IOException {
        File filesDir = getFilesDir();
        File dataDir = new File(filesDir, "data");
        File saveDir = new File(filesDir, "save");

        if (!dataDir.exists() && !dataDir.mkdirs()) {
            throw new IOException("Cannot create " + dataDir);
        }
        if (!saveDir.exists() && !saveDir.mkdirs()) {
            throw new IOException("Cannot create " + saveDir);
        }

        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        long installedVersion = prefs.getLong(KEY_INSTALLED_VERSION, -1);
        long currentVersion;
        try {
            currentVersion = getPackageManager()
                .getPackageInfo(getPackageName(), 0).lastUpdateTime;
        } catch (Exception e) {
            currentVersion = 0;
        }

        boolean forceCopy = installedVersion != currentVersion;
        copyAssetDir("data", dataDir, forceCopy);

        prefs.edit().putLong(KEY_INSTALLED_VERSION, currentVersion).apply();
    }

    private void copyAssetDir(String assetPath, File outDir, boolean force) throws IOException {
        AssetManager am = getAssets();
        String[] names = am.list(assetPath);
        if (names == null || names.length == 0) {
            Log.w(TAG, "No assets under '" + assetPath + "'");
            return;
        }
        if (force) {
            Set<String> bundled = new HashSet<>(Arrays.asList(names));
            File[] installed = outDir.listFiles();
            if (installed != null) {
                for (File old : installed) {
                    if (old.isFile() && (old.getName().endsWith(".hd2") || (assetPath.equals("data/i18n") && (old.getName().equals("story.zh.tsv") || old.getName().equals("datacubes.zh.tsv") || old.getName().equals("story-font.bin")))) && !bundled.contains(old.getName()) && !old.delete()) {
                        throw new IOException("Cannot remove obsolete companion " + old);
                    }
                }
            }
        }
        for (String name : names) {
            String childAsset = assetPath + "/" + name;
            File outFile = new File(outDir, name);
            String[] sub = am.list(childAsset);
            if (sub != null && sub.length > 0) {
                if (!outFile.exists() && !outFile.mkdirs()) {
                    throw new IOException("Cannot create " + outFile);
                }
                copyAssetDir(childAsset, outFile, force);
            } else {
                if (!force && outFile.exists()) {
                    continue;
                }
                copyAssetFile(childAsset, outFile);
            }
        }
    }

    private void copyAssetFile(String assetPath, File outFile) throws IOException {
        try (InputStream in = getAssets().open(assetPath);
             OutputStream out = new FileOutputStream(outFile)) {
            byte[] buf = new byte[16 * 1024];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
        }
    }
}
