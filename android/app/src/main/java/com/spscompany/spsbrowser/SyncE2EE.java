package com.spscompany.spsbrowser;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONObject;

import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

import javax.crypto.Cipher;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

/**
 * Zero-Server Cross-Device End-to-End Encrypted Sync (PC <-> Android).
 * Envelope format v2: PBKDF2-HMAC-SHA256 (310,000 iterations) + AES-256-GCM
 * with AAD "sps-e2ee-sync-v2" — bit-for-bit interoperable with Desktop sync.html.
 */
final class SyncE2EE {
    private static final int ITER = 310000;
    private static final byte[] AAD = "sps-e2ee-sync-v2".getBytes(StandardCharsets.UTF_8);

    private SyncE2EE() {}

    private static SecretKeySpec deriveKey(String pass, byte[] salt) throws Exception {
        PBEKeySpec spec = new PBEKeySpec(pass.toCharArray(), salt, ITER, 256);
        byte[] raw = SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256").generateSecret(spec).getEncoded();
        return new SecretKeySpec(raw, "AES");
    }

    static String encryptEnvelope(String pass, JSONObject payload) throws Exception {
        byte[] salt = new byte[16];
        byte[] iv = new byte[12];
        SecureRandom rng = new SecureRandom();
        rng.nextBytes(salt);
        rng.nextBytes(iv);
        SecretKeySpec key = deriveKey(pass, salt);
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.ENCRYPT_MODE, key, new GCMParameterSpec(128, iv));
        c.updateAAD(AAD);
        byte[] ct = c.doFinal(payload.toString().getBytes(StandardCharsets.UTF_8));
        JSONObject env = new JSONObject();
        env.put("v", 2);
        env.put("alg", "AES-256-GCM");
        env.put("kdf", "PBKDF2-SHA256");
        env.put("iter", ITER);
        env.put("salt", Base64.encodeToString(salt, Base64.NO_WRAP));
        env.put("iv", Base64.encodeToString(iv, Base64.NO_WRAP));
        env.put("aad", "sps-e2ee-sync-v2");
        env.put("ct", Base64.encodeToString(ct, Base64.NO_WRAP));
        return env.toString();
    }

    static JSONObject decryptEnvelope(String pass, String raw) throws Exception {
        String s = raw.trim();
        if (s.startsWith("SPSSYNC2:")) {
            s = new String(Base64.decode(s.substring(9), Base64.DEFAULT), StandardCharsets.UTF_8);
        }
        JSONObject env = new JSONObject(s);
        if (env.optInt("v", 0) != 2) throw new IllegalArgumentException("Unsupported sync version");
        byte[] salt = Base64.decode(env.getString("salt"), Base64.DEFAULT);
        byte[] iv = Base64.decode(env.getString("iv"), Base64.DEFAULT);
        byte[] ct = Base64.decode(env.getString("ct"), Base64.DEFAULT);
        SecretKeySpec key = deriveKey(pass, salt);
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(128, iv));
        c.updateAAD(AAD);
        byte[] pt = c.doFinal(ct);
        return new JSONObject(new String(pt, StandardCharsets.UTF_8));
    }

    static void open(Activity act, Store store) {
        SharedPreferences sp = act.getSharedPreferences("sps_power_v50", Context.MODE_PRIVATE);
        LinearLayout box = new LinearLayout(act);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(UI.dp(act, 16), UI.dp(act, 10), UI.dp(act, 16), UI.dp(act, 16));
        box.addView(UI.text(act, "Zero-Server E2EE Sync", 17, UI.TEXT, true));
        box.addView(UI.text(act, "PBKDF2-SHA256 (310k) + AES-256-GCM · PC <-> Android", 12, UI.TEXT2, false));
        box.addView(UI.text(act, "EXPERIMENTAL: Provided as-is. Browser owner is not responsible for any data loss, crypto, or lost passphrase.", 11.5f, UI.DANGER, false));
        box.addView(UI.space(act, 1, 10));

        EditText passBox = UI.field(act, "Sync passphrase (min 8 chars)", true);
        box.addView(passBox);
        box.addView(UI.space(act, 1, 10));

        String[] actions = {
            "Share / Export Encrypted Sync Bundle",
            "Copy Encrypted SPSSYNC2: Sync Code (auto-clears in 30s)",
            "Import from SPSSYNC2: Sync Code or JSON"
        };
        new AlertDialog.Builder(act)
            .setTitle("End-to-End Encrypted Sync")
            .setView(box)
            .setItems(actions, (d, which) -> {
                String pass = passBox.getText().toString();
                if (pass.length() < 8) {
                    Toast.makeText(act, "Passphrase must be at least 8 characters", Toast.LENGTH_SHORT).show();
                    return;
                }
                if (which == 0 || which == 1) {
                    new Thread(() -> {
                        try {
                            JSONObject payload = gather(store, sp);
                            String env = encryptEnvelope(pass, payload);
                            String code = "SPSSYNC2:" + Base64.encodeToString(env.getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP);
                            new Handler(Looper.getMainLooper()).post(() -> {
                                if (which == 0) {
                                    Intent share = new Intent(Intent.ACTION_SEND)
                                        .setType("text/plain")
                                        .putExtra(Intent.EXTRA_SUBJECT, "sps-sync-v2.spssync")
                                        .putExtra(Intent.EXTRA_TEXT, code);
                                    act.startActivity(Intent.createChooser(share, "Send Encrypted Sync Bundle"));
                                } else {
                                    ClipboardManager cm = (ClipboardManager) act.getSystemService(Context.CLIPBOARD_SERVICE);
                                    if (cm != null) cm.setPrimaryClip(ClipData.newPlainText("SPS E2EE Sync", code));
                                    Toast.makeText(act, "Encrypted Sync Code copied (clears in 30s)", Toast.LENGTH_LONG).show();
                                    new Handler(Looper.getMainLooper()).postDelayed(() -> {
                                        try { if (cm != null) cm.setPrimaryClip(ClipData.newPlainText("", "")); } catch (Exception ignored) {}
                                    }, 30000);
                                }
                            });
                        } catch (Exception ex) {
                            new Handler(Looper.getMainLooper()).post(() ->
                                Toast.makeText(act, "Encryption error: " + ex.getMessage(), Toast.LENGTH_SHORT).show());
                        }
                    }).start();
                } else {
                    EditText inp = UI.field(act, "Paste SPSSYNC2:... or .spssync JSON", false);
                    new AlertDialog.Builder(act)
                        .setTitle("Import Encrypted Sync")
                        .setView(inp)
                        .setPositiveButton("Decrypt & Merge", (d2, w2) -> {
                            String raw = inp.getText().toString();
                            new Thread(() -> {
                                try {
                                    JSONObject data = decryptEnvelope(pass, raw);
                                    int n = apply(store, sp, data);
                                    new Handler(Looper.getMainLooper()).post(() ->
                                        Toast.makeText(act, "Decrypted & merged " + n + " item(s)!", Toast.LENGTH_LONG).show());
                                } catch (Exception ex) {
                                    new Handler(Looper.getMainLooper()).post(() ->
                                        Toast.makeText(act, "Wrong passphrase or invalid sync data", Toast.LENGTH_LONG).show());
                                }
                            }).start();
                        })
                        .setNegativeButton("Cancel", null).show();
                }
            })
            .setNegativeButton("Close", null).show();
    }

    private static JSONObject gather(Store store, SharedPreferences sp) throws Exception {
        JSONObject p = new JSONObject();
        p.put("format", "sps-sync-v2");
        p.put("ts", System.currentTimeMillis());
        JSONArray bms = new JSONArray();
        if (store != null) {
            List<JSONObject> list = store.bookmarks();
            for (JSONObject row : list) {
                JSONObject o = new JSONObject();
                o.put("title", row.optString("t", ""));
                o.put("url", row.optString("u", ""));
                bms.put(o);
            }
        }
        p.put("bookmarks", bms);
        p.put("collections", new JSONArray(sp.getString("collections_json", "[]")));
        p.put("note", sp.getString("scratchpad", ""));
        return p;
    }

    private static int apply(Store store, SharedPreferences sp, JSONObject d) throws Exception {
        if (!"sps-sync-v2".equals(d.optString("format"))) throw new IllegalArgumentException("Bad format");
        int merged = 0;
        JSONArray bms = d.optJSONArray("bookmarks");
        if (bms != null && store != null) {
            Set<String> existing = new HashSet<>();
            for (JSONObject row : store.bookmarks()) existing.add(row.optString("u", ""));
            for (int i = 0; i < bms.length(); i++) {
                JSONObject b = bms.optJSONObject(i);
                if (b != null) {
                    String u = b.optString("url", "");
                    String t = b.optString("title", u);
                    if (!u.isEmpty() && !existing.contains(u)) {
                        store.addBookmark(t, u);
                        existing.add(u);
                        merged++;
                    }
                }
            }
        }
        JSONArray cols = d.optJSONArray("collections");
        if (cols != null && cols.length() > 0) {
            JSONArray cur = new JSONArray(sp.getString("collections_json", "[]"));
            for (int i = 0; i < cols.length(); i++) { cur.put(cols.get(i)); merged++; }
            sp.edit().putString("collections_json", cur.toString()).apply();
        }
        String note = d.optString("note", "");
        if (!note.isEmpty()) {
            String curNote = sp.getString("scratchpad", "");
            if (!curNote.contains(note)) {
                sp.edit().putString("scratchpad", curNote.isEmpty() ? note : (curNote + "\n\n" + note)).apply();
                merged++;
            }
        }
        return merged;
    }
}
