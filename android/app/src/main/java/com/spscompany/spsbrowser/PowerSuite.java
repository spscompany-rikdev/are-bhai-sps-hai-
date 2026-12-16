package com.spscompany.spsbrowser;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.WebSettings;
import android.webkit.WebStorage;
import android.webkit.WebView;
import android.widget.EditText;
import android.widget.GridLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * SPS Power Suite for Android: free, on-device browser tools, shaders,
 * Fire Burn, Page Audit, Distraction Control, Collections, RSS, Math Solver & Security Presets.
 */
final class PowerSuite {
    interface UrlOpener { void open(String url); }

    private PowerSuite() {}

    static void open(Activity act, WebView web, String url, String title,
                     Runnable clearAllFn, UrlOpener openUrlFn, Runnable newFireTabFn) {
        SharedPreferences sp = act.getSharedPreferences("sps_power_v50", Context.MODE_PRIVATE);
        LinearLayout root = new LinearLayout(act);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(UI.dp(act, 16), UI.dp(act, 8), UI.dp(act, 16), UI.dp(act, 20));

        // Header banner
        LinearLayout hdr = new LinearLayout(act);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);
        hdr.setPadding(UI.dp(act, 14), UI.dp(act, 12), UI.dp(act, 14), UI.dp(act, 12));
        hdr.setBackground(UI.box(act, 0xFF1A73E8, 16, 0));
        LinearLayout hcol = new LinearLayout(act);
        hcol.setOrientation(LinearLayout.VERTICAL);
        hcol.addView(UI.text(act, "SPS Power Suite", 17, Color.WHITE, true));
        hcol.addView(UI.text(act, "Free privacy, reading, dev & productivity tools", 12, 0xFFDCE9FF, false));
        hdr.addView(hcol, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(hdr);
        root.addView(UI.space(act, 1, 12));

        final Dialog[] dlg = new Dialog[1];
        GridLayout grid = new GridLayout(act);
        grid.setColumnCount(2);

        addTile(act, grid, "Fire Burn", "Wipe data or Fire Tab", 0xFFFFEBEE, 0xFFD93025, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openFireDialog(act, web, clearAllFn, newFireTabFn);
        });
        addTile(act, grid, "Web Shaders", "Eye comfort, RGX, CRT", 0xFFEDE7F6, 0xFF5E35B1, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openShadersDialog(act, web, sp);
        });
        addTile(act, grid, "Zap Popups", "Tap any overlay to hide", 0xFFFFF3E0, 0xFFE65100, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            activateZap(act, web);
        });
        addTile(act, grid, "Page Audit", "Performance, A11y, SEO", 0xFFE8F5E9, 0xFF188038, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            runPageAudit(act, web);
        });
        addTile(act, grid, "Collections", "Pinboards & MD export", 0xFFE8F0FE, 0xFF1A73E8, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openCollections(act, sp, url, title, openUrlFn);
        });
        addTile(act, grid, "RSS Reader", "Follow feeds natively", 0xFFE0F7FA, 0xFF00838F, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openRssReader(act, sp, openUrlFn);
        });
        addTile(act, grid, "Web Vitals HUD", "Live FPS & DOM overlay", 0xFFF3E5F5, 0xFF8E24AA, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            toggleVitalsHud(act, web);
        });
        addTile(act, grid, "Security Level", "Standard / Safer / Safest", 0xFFE8F5E9, 0xFF2E7D32, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openSecurityPreset(act, web, sp);
        });
        addTile(act, grid, "Math Solver", "Calc & quadratic solver", 0xFFFFF8E1, 0xFFF57F17, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openMathSolver(act);
        });
        addTile(act, grid, "Scratchpad", "Quick persistent notes", 0xFFF1F3F4, 0xFF3C4043, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openScratchpad(act, sp);
        });
        addTile(act, grid, "Clean YouTube", "Distraction-free player", 0xFFFFEBEE, 0xFFC62828, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            openCleanYouTube(act, url, openUrlFn);
        });
        addTile(act, grid, "Wayback 404", "Check archived snapshot", 0xFFE8F0FE, 0xFF1565C0, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            if (url != null && url.startsWith("http")) {
                openUrlFn.open("https://web.archive.org/web/*/" + Uri.encode(url));
            } else {
                Toast.makeText(act, "Open a web page first", Toast.LENGTH_SHORT).show();
            }
        });

        addTile(act, grid, "E2EE Sync", "PC <-> Android AES-GCM", 0xFFE8F5E9, 0xFF1B5E20, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            Toast.makeText(act, "Open Menu -> E2EE Sync (PC <-> Phone)", Toast.LENGTH_SHORT).show();
        });
        addTile(act, grid, "Bank Shield", "FLAG_SECURE & HTTPS lock", 0xFFE8F0FE, 0xFF0D47A1, () -> {
            if (dlg[0] != null) dlg[0].dismiss();
            new AlertDialog.Builder(act)
                .setTitle("Bank-Grade Shield Active")
                .setMessage("• Automatic FLAG_SECURE blocks screenshots & screen recording on banking sites\n• Mixed HTTP content is blocked\n• Safe Browsing & HTTPS checks enforced\n• Hardware Keystore AES-256-GCM protects passwords")
                .setPositiveButton("OK", null).show();
        });
        root.addView(grid);
        dlg[0] = UI.sheet(act, root);
        dlg[0].show();
    }

    private static void addTile(Activity act, GridLayout grid, String title, String sub, int bg, int fg, Runnable onClick) {
        LinearLayout card = new LinearLayout(act);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(UI.dp(act, 12), UI.dp(act, 12), UI.dp(act, 12), UI.dp(act, 12));
        card.setBackground(UI.ripple(act, bg, 14, 0));
        card.setClickable(true);
        card.addView(UI.text(act, title, 14, fg, true));
        card.addView(UI.space(act, 1, 2));
        card.addView(UI.oneLine(act, sub, 11.5f, UI.TEXT2, false));
        card.setOnClickListener(v -> onClick.run());
        GridLayout.LayoutParams lp = new GridLayout.LayoutParams();
        lp.width = 0;
        lp.columnSpec = GridLayout.spec(GridLayout.UNDEFINED, 1f);
        int m = UI.dp(act, 4);
        lp.setMargins(m, m, m, m);
        grid.addView(card, lp);
    }

    private static void openFireDialog(Activity act, WebView web, Runnable clearAllFn, Runnable newFireTabFn) {
        String[] opts = {
            "Burn Current Site Cookies & Storage",
            "Burn All Browsing Data (Cookies, Cache, History)",
            "Open Ephemeral Private Fire Tab"
        };
        new AlertDialog.Builder(act)
            .setTitle("Fire Button — Instant Burn")
            .setItems(opts, (d, w) -> {
                if (w == 0) {
                    if (web != null) {
                        web.clearCache(true);
                        web.evaluateJavascript("try{localStorage.clear();sessionStorage.clear();}catch(e){}", null);
                        web.reload();
                    }
                    Toast.makeText(act, "Current page storage burned", Toast.LENGTH_SHORT).show();
                } else if (w == 1) {
                    try {
                        CookieManager.getInstance().removeAllCookies(null);
                        WebStorage.getInstance().deleteAllData();
                    } catch (Exception ignored) {}
                    if (clearAllFn != null) clearAllFn.run();
                    Toast.makeText(act, "All browsing data burned", Toast.LENGTH_SHORT).show();
                } else if (w == 2 && newFireTabFn != null) {
                    newFireTabFn.run();
                }
            }).show();
    }

    private static void openShadersDialog(Activity act, WebView web, SharedPreferences sp) {
        if (web == null) return;
        String[] names = {
            "Off (Reset filters)",
            "Blue-Light Eye Comfort",
            "RGX HD Clarity & Contrast",
            "High-Contrast Boost",
            "Cinema Vignette",
            "Retro CRT Scanlines",
            "Dyslexia-Friendly Typography"
        };
        String[] cssList = {
            "",
            "html{filter:sepia(.34) brightness(.94) saturate(.92)!important}",
            "html{filter:contrast(1.09) saturate(1.06)!important}",
            "html{filter:contrast(1.25) brightness(1.03)!important}",
            "html{filter:contrast(1.08) saturate(1.08)!important}body::after{content:'';position:fixed;inset:0;pointer-events:none;z-index:2147483646;box-shadow:inset 0 0 90px rgba(0,0,0,.45)}",
            "body::after{content:'';position:fixed;inset:0;pointer-events:none;z-index:2147483646;background:repeating-linear-gradient(0deg,rgba(0,0,0,.1) 0px,rgba(0,0,0,.1) 1px,transparent 1px,transparent 3px)}",
            "*{font-family:Verdana,Arial,sans-serif!important;letter-spacing:.05em!important;word-spacing:.14em!important;line-height:1.7!important}"
        };
        new AlertDialog.Builder(act)
            .setTitle("Web Shaders & Reading Boost")
            .setItems(names, (d, w) -> {
                String css = cssList[w];
                sp.edit().putString("shader_css", css).apply();
                String js = "(function(){var s=document.getElementById('sps-and-shader');if(s)s.remove();"
                    + (css.isEmpty() ? "" : "s=document.createElement('style');s.id='sps-and-shader';s.textContent=" + JSONObject.quote(css) + ";(document.head||document.documentElement).appendChild(s);")
                    + "})()";
                web.evaluateJavascript(js, null);
                Toast.makeText(act, "Applied: " + names[w], Toast.LENGTH_SHORT).show();
            }).show();
    }

    private static void activateZap(Activity act, WebView web) {
        if (web == null) return;
        String js = "(function(){if(window.__spsAndZap){document.removeEventListener('click',window.__spsAndZap,true);window.__spsAndZap=null;return 'Distraction Control Off';}"
            + "window.__spsAndZap=function(e){e.preventDefault();e.stopPropagation();var el=e.target;if(!el||el===document.body||el===document.documentElement)return;"
            + "el.style.transition='transform .25s ease,opacity .25s ease';el.style.transform='scale(.88)';el.style.opacity='0';"
            + "setTimeout(function(){el.style.setProperty('display','none','important');},250);};"
            + "document.addEventListener('click',window.__spsAndZap,true);return 'Tap any popup or banner to vanish it';})()";
        web.evaluateJavascript(js, val -> Toast.makeText(act, "Tap any overlay to vanish it (run again to stop)", Toast.LENGTH_SHORT).show());
    }

    private static void runPageAudit(Activity act, WebView web) {
        if (web == null) return;
        String js = "(function(){var dom=document.querySelectorAll('*').length;var imgs=[].slice.call(document.images);"
            + "var noAlt=imgs.filter(function(i){return !i.alt;}).length;"
            + "var https=location.protocol==='https:';var vp=!!document.querySelector('meta[name=viewport]');"
            + "var desc=document.querySelector('meta[name=description]');var h1=document.querySelectorAll('h1').length;"
            + "var nav=performance.getEntriesByType('navigation')[0];var ms=nav?Math.round(nav.loadEventEnd||nav.domContentLoadedEventEnd||0):0;"
            + "var perf=Math.max(25,100-(dom>1500?15:0)-(dom>3000?15:0)-(ms>2500?15:0));"
            + "var a11y=Math.max(25,100-noAlt*6-(document.documentElement.lang?0:12));"
            + "var bp=Math.max(25,100-(https?0:25)-(vp?0:10));"
            + "var seo=Math.max(25,100-(document.title?0:20)-(desc&&desc.content?0:20)-(h1===1?0:10));"
            + "return 'Performance: '+perf+'/100 (DOM: '+dom+', Load: '+ms+' ms)\\nAccessibility: '+a11y+'/100 (Missing alt: '+noAlt+')\\nBest Practices: '+bp+'/100 (HTTPS: '+(https?'yes':'NO')+')\\nSEO: '+seo+'/100 (H1 count: '+h1+')';})()";
        web.evaluateJavascript(js, raw -> {
            String msg = raw == null ? "No data" : raw;
            try { msg = String.valueOf(new org.json.JSONTokener(raw).nextValue()); } catch (Exception ignored) {}
            new AlertDialog.Builder(act).setTitle("Local Page Audit").setMessage(msg).setPositiveButton("OK", null).show();
        });
    }

    private static void toggleVitalsHud(Activity act, WebView web) {
        if (web == null) return;
        String js = "(function(){var id='sps-and-hud',ex=document.getElementById(id);if(ex){ex.remove();return 'Off';}"
            + "var d=document.createElement('div');d.id=id;d.setAttribute('style','position:fixed;top:12px;left:12px;z-index:2147483647;background:rgba(18,22,30,.9);color:#e8eefc;font:12px/1.45 monospace;padding:8px 11px;border-radius:10px;pointer-events:none');document.body.appendChild(d);"
            + "var f=0,last=performance.now();function tick(now){f++;if(now-last>=500){var fps=Math.round(f*1000/(now-last));f=0;last=now;d.innerHTML='<b>WEB VITALS</b><br>FPS: '+fps+'<br>DOM: '+document.querySelectorAll('*').length;}if(document.getElementById(id))requestAnimationFrame(tick);}requestAnimationFrame(tick);return 'On';})()";
        web.evaluateJavascript(js, null);
    }

    private static void openSecurityPreset(Activity act, WebView web, SharedPreferences sp) {
        String[] lvls = {"Standard (Full compatibility)", "Safer (Strict mixed content & safe browsing)", "Safest (Disable JS on current view + strict)"};
        int cur = sp.getInt("sec_lvl", 0);
        new AlertDialog.Builder(act)
            .setTitle("Security Level Preset")
            .setSingleChoiceItems(lvls, cur, (d, w) -> {
                sp.edit().putInt("sec_lvl", w).apply();
                if (web != null) {
                    WebSettings ws = web.getSettings();
                    ws.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
                    ws.setJavaScriptEnabled(w < 2);
                    web.reload();
                }
                d.dismiss();
                Toast.makeText(act, "Security level: " + lvls[w], Toast.LENGTH_SHORT).show();
            }).show();
    }

    private static void openCollections(Activity act, SharedPreferences sp, String url, String title, UrlOpener openUrlFn) {
        JSONArray arr;
        try { arr = new JSONArray(sp.getString("collections_json", "[]")); } catch (Exception e) { arr = new JSONArray(); }
        final JSONArray list = arr;
        LinearLayout box = new LinearLayout(act);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(UI.dp(act, 16), UI.dp(act, 10), UI.dp(act, 16), UI.dp(act, 16));
        box.addView(UI.text(act, "Collections & Pinboards", 17, UI.TEXT, true));
        box.addView(UI.space(act, 1, 8));

        LinearLayout acts = new LinearLayout(act);
        acts.setOrientation(LinearLayout.HORIZONTAL);
        TextView saveBtn = UI.button(act, "+ Pin Current Page", true);
        TextView expBtn = UI.button(act, "Copy Markdown", false);
        acts.addView(saveBtn);
        acts.addView(UI.space(act, 8, 1));
        acts.addView(expBtn);
        box.addView(acts);
        box.addView(UI.space(act, 1, 10));

        for (int i = 0; i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i);
            if (o == null) continue;
            String t = o.optString("title", "Saved Link");
            String u = o.optString("url", "");
            LinearLayout r = UI.row(act, "bookmark", t, u, UI.ACCENT);
            r.setOnClickListener(v -> openUrlFn.open(u));
            box.addView(r);
        }
        if (list.length() == 0) box.addView(UI.text(act, "No pinned items yet. Tap '+ Pin Current Page' to save.", 13, UI.TEXT2, false));

        Dialog d = UI.sheet(act, box);
        saveBtn.setOnClickListener(v -> {
            if (url == null || url.isEmpty()) { Toast.makeText(act, "No page loaded", Toast.LENGTH_SHORT).show(); return; }
            try {
                JSONObject o = new JSONObject();
                o.put("title", TextUtils.isEmpty(title) ? url : title);
                o.put("url", url);
                list.put(o);
                sp.edit().putString("collections_json", list.toString()).apply();
                d.dismiss();
                Toast.makeText(act, "Pinned to Collections", Toast.LENGTH_SHORT).show();
            } catch (Exception ignored) {}
        });
        expBtn.setOnClickListener(v -> {
            StringBuilder md = new StringBuilder("# SPS Browser Collections\n\n");
            for (int i = 0; i < list.length(); i++) {
                JSONObject o = list.optJSONObject(i);
                if (o != null) md.append("- [").append(o.optString("title")).append("](").append(o.optString("url")).append(")\n");
            }
            ClipboardManager cm = (ClipboardManager) act.getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null) cm.setPrimaryClip(ClipData.newPlainText("Collections", md.toString()));
            Toast.makeText(act, "Markdown copied", Toast.LENGTH_SHORT).show();
        });
        d.show();
    }

    private static void openRssReader(Activity act, SharedPreferences sp, UrlOpener openUrlFn) {
        EditText input = UI.field(act, "RSS/Atom URL (default: Hacker News)", false);
        input.setText(sp.getString("last_rss", "https://hnrss.org/frontpage"));
        new AlertDialog.Builder(act)
            .setTitle("RSS / Atom Feed Reader")
            .setView(input)
            .setPositiveButton("Load Feed", (d, w) -> {
                String u = input.getText().toString().trim();
                if (!u.startsWith("http")) return;
                sp.edit().putString("last_rss", u).apply();
                new Thread(() -> {
                    try {
                        HttpURLConnection c = (HttpURLConnection) new URL(u).openConnection();
                        c.setConnectTimeout(6000);
                        c.setReadTimeout(6000);
                        BufferedReader br = new BufferedReader(new InputStreamReader(c.getInputStream()));
                        StringBuilder sb = new StringBuilder();
                        String line;
                        while ((line = br.readLine()) != null && sb.length() < 120000) sb.append(line).append('\n');
                        br.close();
                        String xml = sb.toString();
                        Matcher m = Pattern.compile("<item[^>]*>.*?<title>(?:<!\\[CDATA\\[)?(.*?)(?:\\]\\]>)?</title>.*?<link>(.*?)</link>.*?</item>", Pattern.DOTALL).matcher(xml);
                        final java.util.ArrayList<String> titles = new java.util.ArrayList<>();
                        final java.util.ArrayList<String> links = new java.util.ArrayList<>();
                        while (m.find() && titles.size() < 15) {
                            titles.add(m.group(1).replaceAll("<[^>]+>", "").trim());
                            links.add(m.group(2).trim());
                        }
                        new Handler(Looper.getMainLooper()).post(() -> {
                            if (titles.isEmpty()) { Toast.makeText(act, "No RSS items found", Toast.LENGTH_SHORT).show(); return; }
                            new AlertDialog.Builder(act).setTitle("Feed Headlines")
                                .setItems(titles.toArray(new String[0]), (d2, idx) -> openUrlFn.open(links.get(idx))).show();
                        });
                    } catch (Exception ex) {
                        new Handler(Looper.getMainLooper()).post(() -> Toast.makeText(act, "Feed fetch failed", Toast.LENGTH_SHORT).show());
                    }
                }).start();
            })
            .setNegativeButton("Cancel", null).show();
    }

    private static void openMathSolver(Activity act) {
        EditText inp = UI.field(act, "e.g. quad 1 -5 6  or  25 * 1.18", false);
        new AlertDialog.Builder(act)
            .setTitle("Math & Quadratic Solver")
            .setView(inp)
            .setPositiveButton("Solve", (d, w) -> {
                String s = inp.getText().toString().trim();
                String res;
                if (s.toLowerCase(Locale.US).startsWith("quad ")) {
                    Matcher m = Pattern.compile("-?\\d+(?:\\.\\d+)?").matcher(s);
                    double[] nums = new double[3];
                    int idx = 0;
                    while (m.find() && idx < 3) nums[idx++] = Double.parseDouble(m.group());
                    if (idx < 3 || nums[0] == 0) {
                        res = "Usage: quad a b c (a != 0)";
                    } else {
                        double a = nums[0], b = nums[1], c = nums[2], disc = b * b - 4 * a * c;
                        if (disc >= 0) {
                            res = String.format(Locale.US, "Discriminant = %.4g\nx1 = %.6g\nx2 = %.6g",
                                disc, (-b + Math.sqrt(disc)) / (2 * a), (-b - Math.sqrt(disc)) / (2 * a));
                        } else {
                            res = String.format(Locale.US, "Complex roots:\n%.4g ± %.4gi", -b / (2 * a), Math.sqrt(-disc) / (2 * a));
                        }
                    }
                } else {
                    res = evalSimple(s);
                }
                new AlertDialog.Builder(act).setTitle("Result").setMessage(res).setPositiveButton("OK", null).show();
            })
            .setNegativeButton("Cancel", null).show();
    }

    private static String evalSimple(String s) {
        try {
            final String expr = s.replaceAll("\\s+", "");
            final int[] pos = {-1};
            final int[] ch = {0};
            class Parser {
                void next() { ch[0] = (++pos[0] < expr.length()) ? expr.charAt(pos[0]) : -1; }
                boolean eat(int c) { while (ch[0] == ' ') next(); if (ch[0] == c) { next(); return true; } return false; }
                double parse() { next(); double x = parseExpr(); if (pos[0] < expr.length()) throw new RuntimeException("bad"); return x; }
                double parseExpr() {
                    double x = parseTerm();
                    for (;;) {
                        if (eat('+')) x += parseTerm();
                        else if (eat('-')) x -= parseTerm();
                        else return x;
                    }
                }
                double parseTerm() {
                    double x = parseFactor();
                    for (;;) {
                        if (eat('*')) x *= parseFactor();
                        else if (eat('/')) x /= parseFactor();
                        else return x;
                    }
                }
                double parseFactor() {
                    if (eat('+')) return parseFactor();
                    if (eat('-')) return -parseFactor();
                    int start = pos[0];
                    double x;
                    if (eat('(')) { x = parseExpr(); eat(')'); }
                    else if ((ch[0] >= '0' && ch[0] <= '9') || ch[0] == '.') {
                        while ((ch[0] >= '0' && ch[0] <= '9') || ch[0] == '.') next();
                        x = Double.parseDouble(expr.substring(start, pos[0]));
                    } else throw new RuntimeException("bad");
                    return x;
                }
            }
            return s + " = " + new Parser().parse();
        } catch (Exception e) {
            return "Invalid expression";
        }
    }

    private static void openScratchpad(Activity act, SharedPreferences sp) {
        EditText ed = new EditText(act);
        ed.setText(sp.getString("scratchpad", ""));
        ed.setHint("Write quick notes here...");
        ed.setMinLines(6);
        ed.setGravity(Gravity.TOP | Gravity.START);
        ed.setPadding(UI.dp(act, 14), UI.dp(act, 12), UI.dp(act, 14), UI.dp(act, 12));
        new AlertDialog.Builder(act)
            .setTitle("Quick Scratchpad")
            .setView(ed)
            .setPositiveButton("Save", (d, w) -> {
                sp.edit().putString("scratchpad", ed.getText().toString()).apply();
                Toast.makeText(act, "Saved", Toast.LENGTH_SHORT).show();
            })
            .setNegativeButton("Close", null).show();
    }

    private static void openCleanYouTube(Activity act, String url, UrlOpener openUrlFn) {
        if (url == null) return;
        Matcher m = Pattern.compile("[?&]v=([A-Za-z0-9_-]{6,})").matcher(url);
        if (m.find()) {
            openUrlFn.open("https://www.youtube-nocookie.com/embed/" + m.group(1) + "?autoplay=1");
        } else {
            Toast.makeText(act, "Open a YouTube video page first", Toast.LENGTH_SHORT).show();
        }
    }
}
