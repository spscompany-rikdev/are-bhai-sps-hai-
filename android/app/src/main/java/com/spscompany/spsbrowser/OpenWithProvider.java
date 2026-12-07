package com.spscompany.spsbrowser;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.pdf.PdfRenderer;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.util.Locale;

/**
 * Serves the files that other apps hand to SPS Browser ("Open with"), from a private cache folder.
 * Only this app can read it (not exported). The page loads the content:// address that this provider answers.
 *   /f/ID/NAME  the copied file itself
 *   /w/ID.html  a small viewer page (PDF pages, audio, video, MHTML)
 *   /p/ID/N.png one rendered page of a PDF
 */
public class OpenWithProvider extends ContentProvider {
    static final String AUTHORITY = "com.spscompany.spsbrowser.openwith";

    static File root(android.content.Context c) {
        File d = new File(c.getCacheDir(), "openwith");
        if (!d.exists()) d.mkdirs();
        return d;
    }

    static Uri fileUri(String id, String name) {
        return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath("f").appendPath(id).appendPath(name).build();
    }

    static Uri viewerUri(String id) {
        return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath("w").appendPath(id + ".html").build();
    }

    static Uri pageUri(String id, int n) {
        return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath("p").appendPath(id).appendPath(n + ".png").build();
    }

    static String mimeFor(String name) {
        String n = name == null ? "" : name.toLowerCase(Locale.ROOT);
        int dot = n.lastIndexOf('.');
        String ext = dot >= 0 ? n.substring(dot + 1) : "";
        switch (ext) {
            case "html": case "htm": return "text/html";
            case "xhtml": case "xht": return "application/xhtml+xml";
            case "pdf": return "application/pdf";
            case "txt": case "log": case "md": case "csv": case "json": case "js": case "css": case "ini": case "yaml": case "yml": return "text/plain";
            case "xml": return "text/xml";
            case "png": return "image/png";
            case "jpg": case "jpeg": case "jfif": return "image/jpeg";
            case "gif": return "image/gif";
            case "webp": return "image/webp";
            case "svg": return "image/svg+xml";
            case "avif": return "image/avif";
            case "bmp": return "image/bmp";
            case "ico": return "image/x-icon";
            case "mp3": return "audio/mpeg";
            case "m4a": case "aac": return "audio/mp4";
            case "ogg": case "oga": case "opus": return "audio/ogg";
            case "wav": return "audio/wav";
            case "flac": return "audio/flac";
            case "mp4": case "m4v": return "video/mp4";
            case "webm": return "video/webm";
            case "mkv": return "video/x-matroska";
            case "mov": return "video/quicktime";
            case "ogv": return "video/ogg";
            case "mhtml": case "mht": return "multipart/related";
            default: return "application/octet-stream";
        }
    }

    private File resolve(Uri uri) throws FileNotFoundException {
        java.util.List<String> seg = uri.getPathSegments();
        if (seg.size() < 2) throw new FileNotFoundException(uri.toString());
        String kind = seg.get(0);
        String id = seg.get(1);
        if (!id.matches("[A-Za-z0-9_-]{1,64}") && !id.matches("[A-Za-z0-9_-]{1,64}\\.html")) throw new FileNotFoundException("bad id");
        File base = root(getContext());
        if (kind.equals("f") && seg.size() == 3) {
            File f = new File(new File(base, id), seg.get(2));
            if (!f.getParentFile().equals(new File(base, id))) throw new FileNotFoundException("bad name");
            if (f.isFile()) return f;
        } else if (kind.equals("w") && seg.size() == 2) {
            File f = new File(new File(base, id.replace(".html", "")), "_viewer.html");
            if (f.isFile()) return f;
        } else if (kind.equals("p") && seg.size() == 3) {
            File dir = new File(base, id);
            File png = new File(dir, "_p" + seg.get(2));
            if (!png.isFile()) renderPage(dir, seg.get(2), png);
            if (png.isFile()) return png;
        }
        throw new FileNotFoundException(uri.toString());
    }

    private void renderPage(File dir, String pageName, File out) throws FileNotFoundException {
        File pdf = null;
        File[] kids = dir.listFiles();
        if (kids != null) for (File k : kids) if (k.getName().toLowerCase(Locale.ROOT).endsWith(".pdf")) { pdf = k; break; }
        if (pdf == null) throw new FileNotFoundException("no pdf");
        int n;
        try { n = Integer.parseInt(pageName.replace(".png", "")); } catch (NumberFormatException e) { throw new FileNotFoundException("bad page"); }
        try (ParcelFileDescriptor pfd = ParcelFileDescriptor.open(pdf, ParcelFileDescriptor.MODE_READ_ONLY);
             PdfRenderer r = new PdfRenderer(pfd)) {
            if (n < 1 || n > r.getPageCount()) throw new FileNotFoundException("page out of range");
            try (PdfRenderer.Page p = r.openPage(n - 1)) {
                float scale = 1400f / Math.max(1, p.getWidth());
                int w = Math.max(1, Math.round(p.getWidth() * scale));
                int h = Math.max(1, Math.round(p.getHeight() * scale));
                Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
                new Canvas(bmp).drawColor(Color.WHITE);
                p.render(bmp, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY);
                try (FileOutputStream fo = new FileOutputStream(out)) { bmp.compress(Bitmap.CompressFormat.PNG, 90, fo); }
                bmp.recycle();
            }
        } catch (FileNotFoundException e) {
            throw e;
        } catch (Exception e) {
            throw new FileNotFoundException("render failed: " + e.getMessage());
        }
    }

    @Override public boolean onCreate() { return true; }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) throw new FileNotFoundException("read only");
        return ParcelFileDescriptor.open(resolve(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override public String getType(Uri uri) {
        java.util.List<String> seg = uri.getPathSegments();
        if (seg.isEmpty()) return null;
        if (seg.get(0).equals("w")) return "text/html";
        if (seg.get(0).equals("p")) return "image/png";
        String m = mimeFor(seg.get(seg.size() - 1));
        return m;
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] args, String sort) {
        try {
            File f = resolve(uri);
            MatrixCursor c = new MatrixCursor(new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE});
            c.addRow(new Object[]{f.getName(), f.length()});
            return c;
        } catch (FileNotFoundException e) { return null; }
    }

    @Override public Uri insert(Uri uri, ContentValues values) { return null; }
    @Override public int delete(Uri uri, String selection, String[] args) { return 0; }
    @Override public int update(Uri uri, ContentValues values, String selection, String[] args) { return 0; }
}
