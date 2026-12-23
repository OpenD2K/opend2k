package org.opend2k;

import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * HTTPS downloads and workshop uploads on Android (src/platform/http_client_android.cpp calls request() through
 * JNI from a worker thread). Same rules as the other platforms' backends (src/platform/http_client.hpp):
 * HTTPS only (plain http only to localhost, for tests), redirects followed by hand and never to a
 * non-HTTPS URL (and not at all for uploads and requests with a key), "Range: bytes=N-" to resume, a generic User-Agent, no cookies or other identifying
 * headers. The body goes to native code in chunks; the native side is polled for a cancel.
 */
public final class HttpBridge {
    private HttpBridge() {}

    // Native callbacks (libmain.so); ctx is the C++ request.
    private static native boolean nativeOnStart(long ctx, int status, boolean partial, long contentLength);
    private static native boolean nativeOnData(long ctx, byte[] data, int n);
    private static native boolean nativeCancelled(long ctx);
    private static native boolean nativeOnError(long ctx, byte[] data, int n);
    private static native int nativeReadUpload(long ctx, byte[] buffer, int offset);

    private static boolean allowed(URL u) {
        final String p = u.getProtocol();
        if ("https".equalsIgnoreCase(p)) return true;
        if (!"http".equalsIgnoreCase(p)) return false;
        final String h = u.getHost();
        return "localhost".equalsIgnoreCase(h) || "127.0.0.1".equals(h) || "[::1]".equals(h) || "::1".equals(h);
    }

    /**
     * Returns "" when the whole body was delivered, else the error ("cancelled", "aborted",
     * "write failed", "HTTP 404", ...). The final status / partial / length reach nativeOnStart (2xx only);
     * statusOut[0] gets the final HTTP status (0 = no response).
     */
    public static String request(long ctx, String url, long resumeFrom, int connectMs, int stallMs,
                                 int uploadBytes, String userAgent, String bearer, int[] statusOut) {
        HttpURLConnection c = null;
        try {
            URL u = new URL(url);
            // Uploads and requests with a key stay where they are: the key never travels along a redirect.
            final boolean stay = uploadBytes > 0 || !bearer.isEmpty();
            final boolean startedSecure = "https".equalsIgnoreCase(u.getProtocol());
            for (int hop = 0; ; ++hop) {
                if (!allowed(u) || (startedSecure && !"https".equalsIgnoreCase(u.getProtocol())))
                    return "refused a redirect to a non-https URL";
                c = (HttpURLConnection) u.openConnection();
                c.setInstanceFollowRedirects(false);
                c.setUseCaches(false);
                c.setConnectTimeout(connectMs);
                c.setReadTimeout(stallMs);
                c.setRequestProperty("User-Agent", userAgent);
                c.setRequestProperty("Accept-Encoding", "identity");  // byte ranges of the file itself
                if (!bearer.isEmpty()) c.setRequestProperty("Authorization", "Bearer " + bearer);
                if (resumeFrom > 0) c.setRequestProperty("Range", "bytes=" + resumeFrom + "-");
                if (uploadBytes > 0) {
                    c.setRequestMethod("POST");
                    c.setDoOutput(true);
                    c.setRequestProperty("Content-Type", "application/octet-stream");
                    c.setFixedLengthStreamingMode(uploadBytes);
                    byte[] buffer = new byte[64 * 1024];
                    try (OutputStream out = c.getOutputStream()) {
                        for (int offset = 0; offset < uploadBytes; ) {
                            int n = nativeReadUpload(ctx, buffer, offset);
                            if (n <= 0) return "cancelled";
                            out.write(buffer, 0, n);
                            offset += n;
                        }
                    }
                }
                final int status = c.getResponseCode();
                statusOut[0] = status;
                if (nativeCancelled(ctx)) return "cancelled";
                if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                    if (stay) return "refused a redirect";
                    final String loc = c.getHeaderField("Location");
                    c.disconnect();
                    c = null;
                    if (loc == null || hop >= 10) return "too many redirects";
                    u = new URL(u, loc);
                    continue;
                }
                if (status < 200 || status >= 300) {
                    try (InputStream in = c.getErrorStream()) {
                        final byte[] buf = new byte[1024];
                        for (int n; in != null && (n = in.read(buf)) > 0; )
                            if (!nativeOnError(ctx, buf, n)) break;
                    } catch (java.io.IOException e) {
                        // The status says enough.
                    }
                    return "HTTP " + status;
                }
                if (!nativeOnStart(ctx, status, status == 206, c.getContentLengthLong())) return "aborted";
                final byte[] buf = new byte[256 * 1024];
                try (InputStream in = c.getInputStream()) {
                    for (;;) {
                        if (nativeCancelled(ctx)) return "cancelled";
                        final int n = in.read(buf);
                        if (n < 0) break;  // end of the body
                        if (n > 0 && !nativeOnData(ctx, buf, n)) return "write failed";
                    }
                }
                return "";
            }
        } catch (java.net.SocketTimeoutException e) {
            return "timed out";
        } catch (Exception e) {
            final String m = e.getMessage();
            return e.getClass().getSimpleName() + (m != null ? ": " + m : "");
        } finally {
            if (c != null) c.disconnect();
        }
    }
}
