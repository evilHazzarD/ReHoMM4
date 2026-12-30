package games.hazzard.heroes4;

import java.io.InputStream;
import java.security.MessageDigest;
import java.util.Locale;

// The same strict ABI/name/URL contract as the native release metadata parser.
final class ApkUpdatePolicy {
    private ApkUpdatePolicy() {}
    static boolean valid(String url, String tag, long size, String digest) {
        return tag != null && tag.matches("v[0-9]+\\.[0-9]+(?:\\.[0-9]+)?")
                && size > 0 && digest != null && digest.matches("[0-9a-f]{64}")
                && url.equals("https://github.com/evilHazzarD/ReHoMM4/releases/download/"
                        + tag + "/reHoMM4-" + tag + "-android_arm64.apk");
    }
    static long versionCode(String tag) {
        try {
            String[] v = tag.substring(1).split("\\.");
            return Math.addExact(Math.addExact(Math.multiplyExact(Long.parseLong(v[0]), 10000),
                    Math.multiplyExact(Long.parseLong(v[1]), 100)), v.length > 2 ? Long.parseLong(v[2]) : 0);
        } catch (RuntimeException e) { return -1; }
    }
    static boolean reusable(String state) {
        return state.equals("pending") || state.startsWith("downloading|")
                || state.equals("verifying") || state.equals("ready");
    }
    static long progress(long bytes, long size) {
        return Math.min(99, (long)(100.0 * Math.max(0, bytes) / Math.max(1, size)));
    }
    static boolean verify(InputStream in, long size, String digest) throws Exception {
        MessageDigest sha = MessageDigest.getInstance("SHA-256");
        byte[] buf = new byte[64 * 1024];
        long read = 0;
        for (int n; (n = in.read(buf)) != -1;) {
            read += n;
            if (read > size) return false;
            sha.update(buf, 0, n);
        }
        StringBuilder actual = new StringBuilder(64);
        for (byte b : sha.digest()) actual.append(String.format(Locale.ROOT, "%02x", b & 255));
        return read == size && digest.equals(actual.toString());
    }
}
