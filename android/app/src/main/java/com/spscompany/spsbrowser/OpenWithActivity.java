package com.spscompany.spsbrowser;

import android.app.Activity;
import android.app.SearchManager;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.pdf.PdfRenderer;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.Base64;
import android.util.Patterns;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;
import java.util.UUID;
import java.util.regex.Matcher;

/**
 * The "Open with" door of SPS Browser (phone). Android's chooser lists the app for web links, web pages, PDFs, text,
 * images, audio, video, MHTML, JSON and XML, and as a share target for links and text. This activity copies a file the
 * other app handed over into the private cache, picks the right viewer and hands the address to MainActivity, which
 * opens it in a new tab. No existing file of the app was changed.
 */
public class OpenWithActivity extends Activity {
    private static final long MAX_BYTES = 512L * 1024 * 1024;
    private static final String[] ENGINE_URLS = {"https://www.google.com/search", "https://duckduckgo.com/",
            "https://www.bing.com/search", "https://search.brave.com/search", "https://www.ecosia.org/search"};

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        try {
            String target = resolveTarget(getIntent());
            if (target == null) {
                Toast.makeText(this, "SPS Browser cannot open this", Toast.LENGTH_LONG).show();
            } else {
                Intent go = new Intent(this, MainActivity.class);
                go.setData(Uri.parse(target));
                go.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
                startActivity(go);
            }
        } catch (Exception e) {
            Toast.makeText(this, "Could not open the file: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
        finish();
    }

    private String resolveTarget(Intent in) throws Exception {
        if (in == null) return null;
        String action = in.getAction() == null ? "" : in.getAction();
        cleanOld();
        if (Intent.ACTION_WEB_SEARCH.equals(action)) {
            String q = in.getStringExtra(SearchManager.QUERY);
            return q == null || q.trim().isEmpty() ? null : searchUrl(q.trim());
        }
        if (Intent.ACTION_SEND.equals(action)) {
            Uri stream = in.getParcelableExtra(Intent.EXTRA_STREAM);
            if (stream != null) return fromFile(stream, in.getType());
            CharSequence text = in.getCharSequenceExtra(Intent.EXTRA_TEXT);
            if (text == null) return null;
            String s = text.toString().trim();
            Matcher m = Patterns.WEB_URL.matcher(s);
            if (m.find()) {
                String u = m.group();
                if (!u.contains("://")) u = "https://" + u;
                return u;
            }
            return s.isEmpty() ? null : searchUrl(s);
        }
        Uri data = in.getData();
        if (data == null) return null;
        String scheme = data.getScheme() == null ? "" : data.getScheme().toLowerCase(Locale.ROOT);
        if (scheme.equals("http") || scheme.equals("https")) return data.toString();
        if (scheme.equals("content") || scheme.equals("file")) return fromFile(data, in.getType());
        return null;
    }

    private String searchUrl(String q) throws Exception {
        int e = 0;
        try {
            e = getSharedPreferences(new Profiles(this).prefsName(new Profiles(this).activeId()), MODE_PRIVATE).getInt("engine", 0);
        } catch (Exception ignored) { }
        e = Math.max(0, Math.min(ENGINE_URLS.length - 1, e));
        return ENGINE_URLS[e] + "?q=" + URLEncoder.encode(q, "UTF-8");
    }

    /** Copies the file into the private cache and returns the address the tab should load. */
    private String fromFile(Uri src, String intentType) throws Exception {
        String name = displayName(src);
        String safe = name.replaceAll("[^A-Za-z0-9._-]", "_");
        if (safe.isEmpty() || safe.startsWith(".")) safe = "file" + safe;
        if (safe.length() > 80) safe = safe.substring(safe.length() - 80);
        String type = OpenWithProvider.mimeFor(safe);
        if (type.equals("application/octet-stream")) {
            String t = intentType != null ? intentType : getContentResolver().getType(src);
            if (t != null && !t.equals("*/*")) {
                type = t.toLowerCase(Locale.ROOT);
                safe = withExtension(safe, type);
            }
        }
        String id = UUID.randomUUID().toString().replace("-", "");
        File dir = new File(OpenWithProvider.root(this), id);
        dir.mkdirs();
        File out = new File(dir, safe);
        long total = 0;
        try (InputStream is = getContentResolver().openInputStream(src); OutputStream os = new FileOutputStream(out)) {
            if (is == null) throw new Exception("the other app did not share the file");
            byte[] buf = new byte[64 * 1024];
            int n;
            while ((n = is.read(buf)) > 0) {
                total += n;
                if (total > MAX_BYTES) throw new Exception("file is larger than 512 MB");
                os.write(buf, 0, n);
            }
        }
        String ext = safe.toLowerCase(Locale.ROOT);
        Uri direct = OpenWithProvider.fileUri(id, safe);
        if (type.equals("application/pdf") || ext.endsWith(".pdf")) return writeViewer(dir, id, pdfPage(dir, id, out, safe)).toString();
        if (type.startsWith("audio/")) return writeViewer(dir, id, mediaPage("audio", direct, safe)).toString();
        if (type.startsWith("video/")) return writeViewer(dir, id, mediaPage("video", direct, safe)).toString();
        if (type.equals("multipart/related") || type.equals("application/x-mimearchive") || ext.endsWith(".mhtml") || ext.endsWith(".mht")) {
            return writeViewer(dir, id, mhtmlPage(out, safe)).toString();
        }
        if (type.equals("application/json") || type.equals("application/ld+json") || type.equals("application/xml")) {
            File txt = new File(dir, ext.endsWith(".xml") ? "view.xml" : "view.txt");
            copy(out, txt);
            return OpenWithProvider.fileUri(id, txt.getName()).toString();
        }
        return direct.toString();
    }

    private static String withExtension(String name, String type) {
        String n = name.toLowerCase(Locale.ROOT);
        String[][] map = {{"text/html", ".html"}, {"application/xhtml+xml", ".xhtml"}, {"application/pdf", ".pdf"}, {"text/plain", ".txt"},
                {"application/json", ".json"}, {"application/xml", ".xml"}, {"text/xml", ".xml"}, {"image/png", ".png"}, {"image/jpeg", ".jpg"},
                {"image/gif", ".gif"}, {"image/webp", ".webp"}, {"image/svg+xml", ".svg"}, {"image/avif", ".avif"}, {"audio/mpeg", ".mp3"},
                {"audio/mp4", ".m4a"}, {"audio/ogg", ".ogg"}, {"audio/wav", ".wav"}, {"video/mp4", ".mp4"}, {"video/webm", ".webm"},
                {"multipart/related", ".mhtml"}};
        for (String[] m : map) if (m[0].equals(type) && !n.endsWith(m[1])) return name + m[1];
        return name;
    }

    private static void copy(File a, File b) throws Exception {
        try (InputStream is = new java.io.FileInputStream(a); OutputStream os = new FileOutputStream(b)) {
            byte[] buf = new byte[64 * 1024];
            int n;
            while ((n = is.read(buf)) > 0) os.write(buf, 0, n);
        }
    }

    private String displayName(Uri u) {
        String name = null;
        if ("content".equals(u.getScheme())) {
            try (Cursor c = getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
                if (c != null && c.moveToFirst()) name = c.getString(0);
            } catch (Exception ignored) { }
        }
        if (name == null || name.isEmpty()) name = u.getLastPathSegment();
        return name == null || name.isEmpty() ? "file" : name;
    }

    private Uri writeViewer(File dir, String id, String html) throws Exception {
        try (OutputStream os = new FileOutputStream(new File(dir, "_viewer.html"))) { os.write(html.getBytes(StandardCharsets.UTF_8)); }
        return OpenWithProvider.viewerUri(id);
    }

    private static String esc(String s) {
        return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;");
    }

    private static final String CSS = "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            + "<style>:root{color-scheme:light dark}body{margin:0;font:15px system-ui,sans-serif;background:#1c1f26;color:#e8eaed}"
            + "header{position:sticky;top:0;padding:10px 14px;background:#12141a;border-bottom:1px solid #2b2f3a;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;z-index:2}"
            + "img.pg{display:block;margin:10px auto;max-width:100%;height:auto;background:#fff;box-shadow:0 2px 12px #0008}"
            + "audio,video{display:block;margin:24px auto;max-width:100%}.c{display:flex;min-height:60vh;align-items:center;justify-content:center;padding:12px}</style>";

    private String pdfPage(File dir, String id, File pdf, String name) throws Exception {
        int pages;
        try (ParcelFileDescriptor pfd = ParcelFileDescriptor.open(pdf, ParcelFileDescriptor.MODE_READ_ONLY); PdfRenderer r = new PdfRenderer(pfd)) {
            pages = r.getPageCount();
        }
        StringBuilder sb = new StringBuilder("<!doctype html><html><head><meta charset='utf-8'><title>").append(esc(name)).append("</title>").append(CSS).append("</head><body><header>")
                .append(esc(name)).append(" &middot; ").append(pages).append(pages == 1 ? " page" : " pages").append("</header>");
        for (int i = 1; i <= pages; i++) {
            sb.append("<img class='pg' loading='lazy' alt='Page ").append(i).append("' src='").append(OpenWithProvider.pageUri(id, i)).append("'>");
        }
        return sb.append("</body></html>").toString();
    }

    private String mediaPage(String tag, Uri src, String name) {
        return "<!doctype html><html><head><meta charset='utf-8'><title>" + esc(name) + "</title>" + CSS + "</head><body><header>" + esc(name)
                + "</header><div class='c'><" + tag + " controls autoplay playsinline src='" + src + "'></" + tag + "></div></body></html>";
    }

    /** Reads a single-file web archive (MHTML): the HTML part with every other part inlined as a data: address. */
    private String mhtmlPage(File f, String name) throws Exception {
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        try (InputStream is = new java.io.FileInputStream(f)) {
            byte[] buf = new byte[64 * 1024];
            int n;
            while ((n = is.read(buf)) > 0) bo.write(buf, 0, n);
        }
        String raw = new String(bo.toByteArray(), StandardCharsets.ISO_8859_1);
        int hdrEnd = raw.indexOf("\r\n\r\n");
        int sepLen = 4;
        if (hdrEnd < 0) { hdrEnd = raw.indexOf("\n\n"); sepLen = 2; }
        if (hdrEnd < 0) throw new Exception("not a web archive");
        String head = raw.substring(0, hdrEnd).replace("\r\n ", " ").replace("\r\n\t", " ");
        Matcher bm = java.util.regex.Pattern.compile("boundary=\"?([^\";\\r\\n]+)\"?", java.util.regex.Pattern.CASE_INSENSITIVE).matcher(head);
        if (!bm.find()) throw new Exception("not a web archive");
        String boundary = "--" + bm.group(1);
        String body = raw.substring(hdrEnd + sepLen);
        String[] parts = body.split(java.util.regex.Pattern.quote(boundary));
        String html = null;
        String htmlCharset = "utf-8";
        Map<String, String> res = new HashMap<>();
        for (String p : parts) {
            int e = p.indexOf("\r\n\r\n");
            int sl = 4;
            if (e < 0) { e = p.indexOf("\n\n"); sl = 2; }
            if (e < 0) continue;
            String h = p.substring(0, e).replace("\r\n ", " ").replace("\r\n\t", " ");
            String content = p.substring(e + sl);
            String ctype = headerValue(h, "Content-Type");
            String enc = headerValue(h, "Content-Transfer-Encoding").toLowerCase(Locale.ROOT);
            String loc = headerValue(h, "Content-Location");
            byte[] bytes = decode(content, enc);
            if (ctype.toLowerCase(Locale.ROOT).startsWith("text/html") && html == null) {
                Matcher cm = java.util.regex.Pattern.compile("charset=\"?([A-Za-z0-9_-]+)", java.util.regex.Pattern.CASE_INSENSITIVE).matcher(ctype);
                if (cm.find()) htmlCharset = cm.group(1);
                html = new String(bytes, java.nio.charset.Charset.forName(htmlCharset));
            } else if (!loc.isEmpty()) {
                String mt = ctype.contains(";") ? ctype.substring(0, ctype.indexOf(';')).trim() : ctype.trim();
                res.put(loc, "data:" + mt + ";base64," + Base64.encodeToString(bytes, Base64.NO_WRAP));
            }
        }
        if (html == null) throw new Exception("the archive has no page");
        for (Map.Entry<String, String> en : res.entrySet()) html = html.replace(en.getKey(), en.getValue());
        // scripts of a saved page do not run: it is a read-only copy
        html = html.replaceAll("(?is)<script\\b.*?</script>", "");
        return html;
    }

    private static String headerValue(String headers, String key) {
        for (String line : headers.split("\r?\n")) {
            if (line.toLowerCase(Locale.ROOT).startsWith(key.toLowerCase(Locale.ROOT) + ":")) return line.substring(key.length() + 1).trim();
        }
        return "";
    }

    private static byte[] decode(String s, String enc) {
        if (enc.equals("base64")) return Base64.decode(s.replaceAll("\\s", ""), Base64.DEFAULT);
        if (enc.equals("quoted-printable")) {
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = s.getBytes(StandardCharsets.ISO_8859_1);
            for (int i = 0; i < b.length; i++) {
                if (b[i] == '=' && i + 2 < b.length) {
                    if (b[i + 1] == '\r' || b[i + 1] == '\n') { i += (b[i + 1] == '\r' && i + 2 < b.length && b[i + 2] == '\n') ? 2 : 1; continue; }
                    try { o.write(Integer.parseInt(new String(b, i + 1, 2, StandardCharsets.ISO_8859_1), 16)); i += 2; continue; } catch (NumberFormatException ignored) { }
                }
                o.write(b[i]);
            }
            return o.toByteArray();
        }
        return s.getBytes(StandardCharsets.ISO_8859_1);
    }

    /** Opened files live one day in the private cache; older ones are removed every time something is opened. */
    private void cleanOld() {
        File[] kids = OpenWithProvider.root(this).listFiles();
        if (kids == null) return;
        long limit = System.currentTimeMillis() - 24L * 60 * 60 * 1000;
        for (File k : kids) if (k.lastModified() < limit) deleteTree(k);
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }
}
