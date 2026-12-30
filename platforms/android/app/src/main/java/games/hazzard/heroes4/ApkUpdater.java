package games.hazzard.heroes4;

import android.app.DownloadManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Environment;
import android.provider.Settings;
import java.io.File;
import java.io.FileInputStream;
import java.util.Arrays;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

// DownloadManager persists downloads and follows the release CDN redirects. The destination
// is app-specific; the system notification never launches an unverified APK. Installation
// is only offered after digest, identity, version and signing-certificate verification.
final class ApkUpdater {
    private static final String MIME = "application/vnd.android.package-archive";
    private static final ExecutorService verifier = Executors.newSingleThreadExecutor();
    private static long checking = -1, verified = -1, rejected = -1;
    private static long verifiedModified = -1, verifiedSize = -1;
    private static String rejection = "verification";
    private ApkUpdater() {}

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("apk_update", Context.MODE_PRIVATE);
    }
    private static DownloadManager manager(Context c) {
        return (DownloadManager)c.getSystemService(Context.DOWNLOAD_SERVICE);
    }
    private static File file(Context c, SharedPreferences p) {
        File dir = c.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS);
        String name = p.getString("file", "");
        // Only the updater's own randomly named file. No arbitrary path supplied by metadata.
        return dir != null && name.matches("rehomm4-update-[0-9a-f-]{36}\\.apk") ? new File(dir, name) : null;
    }

    // Metadata saved when the user requested a download, for offline resume/install.
    static synchronized String pendingRelease(Context c) {
        SharedPreferences p = prefs(c);
        String tag = p.getString("tag", ""), url = p.getString("url", ""), digest = p.getString("digest", "");
        long size = p.getLong("size", -1);
        if (p.getLong("id", -1) < 0 || !ApkUpdatePolicy.valid(url, tag, size, digest)) return "";
        try {
            return new org.json.JSONObject()
                    .put("tag_name", tag)
                    .put("html_url", "https://github.com/evilHazzarD/ReHoMM4/releases/tag/" + tag)
                    .put("assets", new org.json.JSONArray().put(new org.json.JSONObject()
                            .put("name", "reHoMM4-" + tag + "-android_arm64.apk")
                            .put("browser_download_url", url).put("size", size).put("digest", "sha256:" + digest)))
                    .toString();
        } catch (org.json.JSONException e) { return ""; }
    }

    static synchronized boolean start(Context c, String url, String tag, long size, String digest) {
        if (!ApkUpdatePolicy.valid(url, tag, size, digest)) return false;
        SharedPreferences p = prefs(c);
        DownloadManager dm = manager(c);
        if (dm == null) return false;
        long old = p.getLong("id", -1);
        String state = status(c, tag, size, digest);
        if (ApkUpdatePolicy.reusable(state)) return true;
        try {
            if (old >= 0) dm.remove(old); // only our previous, explicitly superseded update
            String name = "rehomm4-update-" + UUID.randomUUID().toString() + ".apk";
            if (c.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) == null) return false;
            long id = dm.enqueue(new DownloadManager.Request(Uri.parse(url))
                    .setTitle("ReHoMM4 " + tag)
                    .setMimeType(MIME)
                    .setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE)
                    .setDestinationInExternalFilesDir(c, Environment.DIRECTORY_DOWNLOADS, name));
            if (id < 0) return false;
            if (!p.edit().putLong("id", id).putString("tag", tag).putString("url", url)
                    .putString("file", name).putLong("size", size).putString("digest", digest).commit()) {
                dm.remove(id);
                return false;
            }
            return true;
        } catch (Exception e) {
            android.util.Log.w("ReHoMM4", "APK enqueue failed", e);
            return false;
        }
    }

    static synchronized String status(Context c, String tag, long expectedSize, String expectedDigest) {
        SharedPreferences p = prefs(c);
        long id = p.getLong("id", -1);
        if (id < 0 || !tag.equals(p.getString("tag", "")) || expectedSize != p.getLong("size", -1)
                || !expectedDigest.equals(p.getString("digest", ""))) return "none";
        DownloadManager dm = manager(c);
        if (dm == null) return "failed|manager";
        try (Cursor q = dm.query(new DownloadManager.Query().setFilterById(id))) {
            if (q == null || !q.moveToFirst()) return "failed|missing";
            int state = q.getInt(q.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS));
            if (state == DownloadManager.STATUS_FAILED) {
                int reason = q.getInt(q.getColumnIndexOrThrow(DownloadManager.COLUMN_REASON));
                if (reason == DownloadManager.ERROR_INSUFFICIENT_SPACE) return "failed|space";
                if (reason == DownloadManager.ERROR_FILE_ALREADY_EXISTS || reason == DownloadManager.ERROR_FILE_ERROR
                        || reason == DownloadManager.ERROR_DEVICE_NOT_FOUND) return "failed|destination";
                if (reason == DownloadManager.ERROR_TOO_MANY_REDIRECTS
                        || reason == DownloadManager.ERROR_HTTP_DATA_ERROR
                        || reason == DownloadManager.ERROR_CANNOT_RESUME) return "failed|network";
                return "failed|" + reason;
            }
            if (state == DownloadManager.STATUS_PAUSED)
                return "pending"; // waits for network/retry; not yet complete
            if (state == DownloadManager.STATUS_PENDING) return "pending";
            if (state == DownloadManager.STATUS_RUNNING) {
                long n = q.getLong(q.getColumnIndexOrThrow(DownloadManager.COLUMN_BYTES_DOWNLOADED_SO_FAR));
                return "downloading|" + ApkUpdatePolicy.progress(n, p.getLong("size", 1));
            }
            if (state != DownloadManager.STATUS_SUCCESSFUL) return "failed|unknown";
            File f = file(c, p);
            if (f == null || !f.isFile() || f.length() != p.getLong("size", -1)) return "failed|size";
            if (rejected == id) return "failed|" + rejection;
            if (verified == id && verifiedModified == f.lastModified() && verifiedSize == f.length()) return "ready";
            if (checking != id) {
                checking = id;
                final Context app = c.getApplicationContext();
                final long size = p.getLong("size", -1);
                final String digest = p.getString("digest", "");
                final String url = p.getString("url", "");
                verifier.execute(() -> verify(app, id, f, url, tag, size, digest));
            }
            return "verifying";
        } catch (Exception e) {
            android.util.Log.w("ReHoMM4", "APK status failed", e);
            return "failed|query";
        }
    }

    private static void verify(Context c, long id, File f, String url, String tag, long size, String digest) {
        boolean ok = false;
        long modified = f.lastModified();
        try (FileInputStream in = new FileInputStream(f)) {
            if (ApkUpdatePolicy.valid(url, tag, size, digest) && ApkUpdatePolicy.verify(in, size, digest)) {
                PackageManager pm = c.getPackageManager();
                PackageInfo installed = pm.getPackageInfo(c.getPackageName(), PackageManager.GET_SIGNING_CERTIFICATES);
                PackageInfo incoming = pm.getPackageArchiveInfo(f.getPath(), PackageManager.GET_SIGNING_CERTIFICATES);
                ok = incoming != null && c.getPackageName().equals(incoming.packageName)
                        && incoming.getLongVersionCode() == ApkUpdatePolicy.versionCode(tag)
                        && incoming.getLongVersionCode() > installed.getLongVersionCode()
                        && incoming.signingInfo != null && installed.signingInfo != null
                        && Arrays.equals(incoming.signingInfo.getApkContentsSigners(),
                                        installed.signingInfo.getApkContentsSigners())
                        && f.length() == size && f.lastModified() == modified;
            }
        } catch (Exception e) {
            android.util.Log.w("ReHoMM4", "APK verification failed", e);
        }
        synchronized (ApkUpdater.class) {
            if (checking == id) checking = -1;
            if (prefs(c).getLong("id", -1) != id) return;
            if (ok) { verified = id; verifiedModified = modified; verifiedSize = size; }
            else { rejected = id; rejection = "verification"; }
        }
    }

    static synchronized String install(HeroesActivity a, String tag, long size, String digest) {
        if (!"ready".equals(status(a, tag, size, digest))) return "failed";
        SharedPreferences p = prefs(a);
        File f = file(a, p);
        File root = a.getExternalFilesDir(null);
        final String doc = f == null || root == null ? null : FilesProvider.idOf(root, f);
        if (doc == null) return "failed";
        try {
            if (!a.getPackageManager().canRequestPackageInstalls()) {
                a.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:" + a.getPackageName())));
                return "permission";
            }
            Uri uri = android.provider.DocumentsContract.buildDocumentUri(FilesProvider.AUTHORITY, doc);
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(uri, MIME);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            intent.setClipData(android.content.ClipData.newRawUri("APK", uri));
            a.startActivity(intent); // system package installer asks for confirmation
            return "opened";
        } catch (Exception e) {
            android.util.Log.w("ReHoMM4", "APK installer launch failed", e);
            return "failed";
        }
    }
}
