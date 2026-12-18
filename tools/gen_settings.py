#!/usr/bin/env python3
"""Builds the settings catalog of SPS Browser (CEF edition) from the 348 settings of the old Python browser (tools/py_settings.json)
plus the CEF-only settings.  Writes:
   ui/assets/settings_catalog.js   (used by the Settings page, search, per-category pages)
   cpp/settings_gen.h              (the C++ whitelist: every key + type + range, so setSetting can validate any of them)
   docs/SETTINGS.md                (human readable list with status)
Run:  python tools/gen_settings.py            (CI runs it with --check and fails when the generated files are stale)"""
import json, os, re, sys
from settings_impl import LIVE, RESTART, GUARD, UI, DESC, LABEL, CHOICES, RANGE

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
py = json.load(open(os.path.join(ROOT, "tools", "py_settings.json"), encoding="utf-8"))

# python key -> key used by the CEF code (the CEF edition already had these under other names)
RENAME = {"js_enabled": "javascript", "ad_blocker": "adblock", "auto_fill": "autofill", "safe_browsing": "threat_protection",
          "youtube_ad_skip": "youtube_shield", "scan_downloads_before_saving": "scan_downloads", "dns_over_https": "secure_dns",
          "custom_homepage_url": "homepage", "tab_memory_limit": "tab_memory_limit"}
# python settings that are replaced by one CEF control (not listed twice)
MERGED = {"proxy_enabled": "proxy_mode", "proxy_host": "proxy_server", "proxy_port": "proxy_server", "proxy_type": "proxy_mode",
          "custom_homepage": "homepage", "tab_preview_on_hover": "tab_preview_hover", "split_view": "split_view_enabled",
          "reading_mode_font": "reader_mode_font", "compact_ui": "compact_mode", "pip_auto_detect": "enable_pip", "pip_mode": "enable_pip",
          "_perm_model_v30": None, "tour_completed": None, "installed_apps": None, "price_tracker": None,
          "session_auto_save_interval": "session_auto_save", "auto_play_media": "block_autoplay_video"}

CATS = [  # id, title, [(sub title, [keys])]
 ("security", "Security & privacy", [
  ("Page content", ["javascript", "plugins_enabled", "storage_enabled", "load_images", "js_popups", "fullscreen", "insecure_content", "dns_prefetch", "error_pages", "custom_error_pages", "xss_auditing", "local_remote_access", "block_data_uri_navigation", "block_top_level_redirect", "block_iframe_sandbox_escape", "block_prototype_pollution", "extension_sandbox", "content_security_audit"]),
  ("Tracking protection", ["security_level", "tracking_prevention_preset", "tracking_protection", "total_cookie_protection", "do_not_track", "block_third_cookies", "block_third_cookies_incognito", "block_social_trackers", "block_cryptomining", "block_referrer_header", "block_etag_tracking", "suppress_tracking_pixels", "block_topics_api", "block_attribution_api", "block_fledge", "block_credential_harvesting", "threat_warnings", "threat_protection", "breach_check"]),
  ("Fingerprinting", ["window_letterboxing", "block_fingerprinting", "block_fingerprinting_canvas", "block_fingerprinting_webgl", "block_fingerprinting_audio", "block_fingerprinting_fonts", "randomize_canvas_noise", "randomize_webgl_vendor", "spoof_screen_resolution", "spoof_hardware_concurrency", "spoof_timezone", "spoof_language", "block_navigator_plugins", "block_connection_type", "block_battery_charging", "block_battery_api"]),
  ("Connections and certificates", ["https_only", "https_upgrade_strict", "hsts_preload_check", "certificate_errors", "certificate_transparency", "insecure_content", "block_mixed_audio_video", "csp_header_injection", "strict_csp_injection", "secure_dns", "dns_over_https_url", "isolate_origins", "block_port_scanning", "block_local_network_access", "sandbox_untrusted_sites"]),
  ("Scams", ["block_scareware"]), ("Device and web APIs", ["block_geolocation", "block_payment_api", "block_midi_api", "block_serial_api", "block_bluetooth_api", "block_webusb", "block_webhid", "block_vr_ar_api", "block_idle_detection", "block_screen_capture", "block_shared_worker", "block_broadcast_channel", "block_file_system_api", "sanitize_clipboard_read", "block_ambient_light_sensor", "block_motion_sensors"]),
  ("Permission prompts", ["block_popups", "block_notification_prompts", "block_geolocation_prompts", "block_camera_prompts", "block_mic_prompts", "block_autoplay_video", "block_autoplay_audio", "web_notifications", "quiet_notification_ui", "popup_exceptions"]),
  ("Cleaning up", ["clear_on_exit", "forgetful_browsing", "private_pin_lock", "kids_mode_enabled", "profile_isolation_strict", "force_safe_search", "safe_player_on", "safe_player_pin"]),
 ]),
 ("lockdown", "Emergency lockdown (v29)", [
  ("Lockdown", ["lockdown_mode", "lockdown_reason", "lockdown_whitelist_only", "lockdown_whitelist", "lockdown_disable_js", "lockdown_block_all_downloads"]),
  ("Emergency switches", ["emergency_disable_webrtc", "emergency_disable_wasm", "emergency_force_https", "emergency_block_domains"]),
 ]),
 ("adblock", "Ad and tracker blocking", [
  ("Blocker", ["adblock", "adblock_cosmetic", "youtube_shield", "filter_auto_update", "notify_blocked", "link_preview", "preload_hover_links", "de_amp_links", "wayback_404_prompt", "duck_player_youtube"]),
 ]),
 ("downloads", "Downloads and download safety", [
  ("Downloads", ["download_path", "ask_download_location", "max_concurrent_downloads", "auto_open_download_folder_after_save", "download_progress_in_title", "open_pdf_in_browser", "auto_open_types"]),
  ("Safe-download scan", ["scan_downloads", "fast_download_scanning", "scan_archives_before_saving", "skip_safe_file_deep_scan", "max_download_scan_mb", "download_scan_sample_kb", "ask_before_large_downloads", "large_download_warning_mb", "trusted_download_domains", "allow_trusted_download_domains", "keep_download_scan_log", "block_unknown_executable_sources", "warn_executable_downloads", "block_double_extension_downloads", "quarantine_blocked_downloads", "block_insecure_downloads", "lockdown_block_all_downloads"]),
 ]),
 ("general", "General", [
  ("Search and start", ["search_engine", "custom_search_engines", "search_shortcuts", "force_safe_search", "instant_answers", "voice_search", "address_suggestions", "search_suggestions", "multi_search", "startup_page", "homepage", "profile_picker_on_start", "restore_tabs", "restore_last_workspace", "save_last_workspace", "run_on_startup", "background_mode", "always_on_top"]),
  ("Language and region", ["language", "timezone", "spell_check", "auto_translate_offer", "user_agent"]),
  ("Forms and passwords", ["save_passwords", "autofill", "address_autofill_enabled", "form_autofill", "save_form_data", "auto_signin", "website_password_gen"]),
 ]),
 ("appearance", "Appearance and animations", [
  ("Theme", ["dark_mode", "follow_system_dark_mode", "theme", "accent_color", "custom_theme", "web_shader_preset", "compact_mode", "font_size", "default_font_size", "min_font_size", "standard_font", "serif_font", "sans_serif_font", "fixed_font", "zoom_factor", "page_zoom_step", "per_site_zoom"]),
  ("Animations", ["animations", "reduce_motion", "ui_sound_effects", "ui_sound_volume", "dropdown_windows", "smooth_scroll", "smooth_tab_switch", "reduce_motion", "flags_reduce_ui_animations", "flags_smooth_scrolling"]),
  ("Window", ["custom_titlebar", "pages_in_dropdown", "vertical_tabs", "tab_position", "web_panels_enabled", "sidebar_visible", "sidebar_width", "sidebar_bookmarks_tree", "show_bookmarks_bar", "show_status_bar", "show_tab_count", "immersive_fullscreen", "toolbar_customizable", "extensions_toolbar_visible", "ext_toolbar_overflow", "focus_mode", "split_view_enabled", "touch_mode"]),
 ]),
 ("tabs", "Tabs and navigation", [
  ("Tabs", ["workspaces_enabled", "two_level_tab_stacks", "tab_peek_enabled", "auto_archive_tabs_hours", "enable_tab_groups", "tab_grouping_auto", "tab_emoji_favicon", "tab_tooltip_full_url", "tab_preview_hover", "double_click_tab_close", "middle_click_new_tab", "scroll_tabs_with_wheel", "tab_audio_indicator", "tab_audio_waveform", "color_per_tab", "open_links_in_background", "open_bookmarks_in_background", "confirm_before_close", "confirm_on_form_close", "confirm_bulk_tab_actions", "close_duplicate_keep_active", "bulk_reload_skips_about_pages", "tab_sort_ignores_prefix_icons", "copy_tabs_include_incognito", "clipboard_multi_url_open_limit", "markdown_export_include_titles", "auto_bookmark_folder_prefix"]),
  ("Navigation", ["mouse_gesture", "overscroll_navigation", "spatial_navigation", "panic_button_hotkey", "url_bar_show_etld", "smart_paste_url", "omnibox_calculator", "unit_converter", "emoji_picker", "scroll_to_top_btn", "custom_shortcuts", "shortcuts_cheatsheet", "default_qr_service"]),
 ]),
 ("newtab", "New-tab page", [
  ("Layout", ["new_tab_page", "new_tab_show_search", "new_tab_show_shortcuts", "newtab_most_visited", "newtab_pinned_sites", "newtab_hidden_sites", "newtab_show_greeting", "new_tab_show_stats", "newtab_show_news", "newtab_news_region", "newtab_news_topic", "newtab_show_weather_widget", "newtab_weather_city"]),
  ("Look", ["new_tab_wallpaper", "newtab_live_wallpaper", "newtab_dashboard_widgets", "newtab_classic_white", "newtab_nature_bg", "newtab_nature_style", "custom_new_tab_html"]),
 ]),
 ("performance", "Performance and stability", [
  ("Memory and energy", ["tab_sleep_enabled", "tab_sleep_minutes", "tab_memory_limit", "memory_saver", "memory_saver_mode", "energy_saver", "efficiency_mode", "cpu_limiter_pct", "ram_limiter_mb", "net_limiter_kbps", "hardware_accel", "safe_graphics", "game_mode", "widevine_auto", "wake_lock", "performance_monitor", "task_manager_enabled"]),
  ("Engine flags (restart needed)", ["flags_gpu_rasterization", "flags_zero_copy", "flags_quic_protocol", "flags_lazy_image_loading", "flags_back_forward_cache", "flags_webrtc_h264", "flags_network_quality_estimator", "flags_force_dark_mode", "widevine_cdm_path"]),
  ("Self-repair (v32)", ["auto_restart_on_hang", "hang_timeout_seconds", "auto_restart_on_lag", "auto_recover_crashed_tabs", "tab_restore_on_crash", "memory_watchdog", "memory_watchdog_limit_mb"]),
  ("Sessions and history", ["session_auto_save", "history_retention_days", "local_sync_enabled", "local_sync_interval_min", "local_sync_what"]),
 ]),
 ("pages", "Page tools and reading", [
  ("Page appearance", ["page_dark_filter", "page_text_only_mode", "auto_dark_mode_sites", "night_shift_enabled", "night_shift_intensity", "custom_css", "custom_css_per_site", "cookie_banner_autodismiss", "reading_mode", "reader_mode_auto", "reader_mode_font", "reading_mode_font_size", "reading_mode_width", "speed_reader_enabled", "speed_reader_wpm", "word_highlight"]),
  ("Built-in viewers and tools", ["screenshot_tool_v2", "screenshot_format", "screenshot_include_scrolled", "color_picker_tool", "json_viewer", "csv_viewer", "markdown_viewer", "clipboard_history_enabled", "clipboard_history_max", "quick_notes_floating", "enable_pip", "devtools_theme", "devtools_dock", "profile_display_name", "work_domains", "is_work_profile", "pinned_extensions", "extension_dev_mode", "update_channel", "check_for_updates", "send_usage_stats"]),
 ]),
 ("access", "Accessibility", [
  ("Seeing and reading", ["high_contrast", "large_cursor", "dyslexia_font", "focus_highlight", "caret_browsing", "accessibility_font_scale", "screen_reader_mode", "keyboard_nav_hints", "text_to_speech", "text_to_speech_auto", "tts_rate"]),
 ]),
 ("system", "Other", [("Other", [])]),
]
# python settings that the CEF edition does not need (replaced by something else)
# blocks the redesigned new-tab page no longer has (bookmarks are in the bookmarks bar and side bar)
REMOVED_NEWTAB = {"new_tab_show_bookmarks", "new_tab_show_recent_history", "new_tab_show_recent_tabs", "new_tab_show_tools", "new_tab_show_workspaces", "newtab_show_todo", "newtab_show_quote"}
SKIP = set(MERGED) | {"feature_pack_menu_enabled"} | REMOVED_NEWTAB

def cef_key(k): return RENAME.get(k, k)
def kind_of(v):
    if isinstance(v, bool): return "bool"
    if isinstance(v, int): return "int"
    if isinstance(v, float): return "num"
    if isinstance(v, dict): return "dict"
    if isinstance(v, list): return "list"
    return "str"

ACR = {"js": "JavaScript", "dns": "DNS", "https": "HTTPS", "http": "HTTP", "ui": "UI", "css": "CSS", "pdf": "PDF", "qr": "QR", "tts": "text-to-speech", "csp": "CSP", "ext": "extension",
       "etag": "ETag", "webgl": "WebGL", "webrtc": "WebRTC", "wasm": "WebAssembly", "api": "API", "pip": "picture-in-picture", "gpu": "GPU", "quic": "QUIC", "csv": "CSV", "json": "JSON", "usb": "USB", "hid": "HID",
       "midi": "MIDI", "vr": "VR", "ar": "AR", "ssl": "SSL", "url": "URL", "wpm": "WPM", "xss": "XSS", "ai": "AI", "cdm": "CDM", "tab": "tab", "sps": "SPS", "ids": "IDs", "ip": "IP", "html": "HTML", "dev": "developer", "mb": "MB", "kb": "KB"}
def auto_label(k):
    ws = [ACR.get(w, w) for w in re.sub(r"^(flags_|block_|lockdown_|emergency_|newtab_|new_tab_)", lambda m: {"flags_": "flag ", "block_": "block ", "lockdown_": "lockdown ", "emergency_": "emergency ", "newtab_": "new tab ", "new_tab_": "new tab "}[m.group(1)], k).replace("_", " ").split()]
    s = " ".join(ws)
    return s[:1].upper() + s[1:]

# ── collect every key ──
settings = {}
for pk, (grp, dv) in py.items():
    if pk in SKIP: continue
    k = cef_key(pk)
    settings[k] = {"key": k, "py": pk, "def": dv, "kind": kind_of(dv), "ver": {"DEFAULT_SETTINGS": "v28", "_V29_EXTRA": "v29", "_V32_EXTRA": "v32", "_V33_EXTRA": "v33", "_V34_EXTRA": "v34"}.get(grp, "")}
# settings only the CEF edition has
CEF_DEFAULT_OVERRIDE = {"download_path": "", "newtab_show_weather_widget": True, "newtab_classic_white": True, "https_only": True, "search_engine": "https://www.google.com/search?q=", "panic_button_hotkey": "F9"}   # stronger / URL-valued defaults than the Python browser
CEF_ONLY = {"custom_titlebar": True, "pages_in_dropdown": True, "memory_watchdog": True, "memory_watchdog_limit_mb": 0, "ask_download_location": False, "https_only": True, "block_double_extension_downloads": True, "agent_enabled": False, "ai_url": "http://127.0.0.1:11434/v1", "ai_model": "llama3.2",
            "proxy_mode": "system", "proxy_server": "", "tab_sleep_minutes": 15, "secure_dns": False, "adblock": True, "dns_over_https_url": "https://cloudflare-dns.com/dns-query",
            "sandbox_level": "high", "sandbox_file_monitor": True, "sandbox_scrub_env": True, "sandbox_temp_jail": True, "sandbox_ask_new_programs": True, "sandbox_job_limits": True,
            "sandbox_linux_bwrap": True, "sandbox_net_isolation": False, "sandbox_block_child_processes": True,
            "vpn_mode": "off", "vpn_kill_switch": True, "vpn_dns_leak_protection": True, "vpn_conf": "", "vpn_auto_connect": False,
            "sync_mode": "off", "sync_folder": "", "sync_encrypt": True, "sync_auto": False,
            "print_default_paper": "A4", "print_default_margins": "default", "print_background": False, "print_headers": True, "print_scale": 100, "print_landscape": False,
            "extensions_enabled": True, "extensions_allow_unpacked": False, "extensions_allow_store": True, "extensions_auto_update": True,
            "newtab_show_greeting": True, "newtab_most_visited": True, "newtab_show_news": True, "newtab_news_region": "US:en", "newtab_news_topic": "top", "newtab_pinned_sites": [], "newtab_hidden_sites": [],
            "per_site_defaults_js": True, "per_site_defaults_images": True,
            "animation_style": "smooth", "animation_speed": 1.0, "tab_open_animation": True, "tab_close_animation": True, "panel_slide_animation": True, "page_transition_animation": True,
            "ripple_effect": True, "icon_style": "outline", "ui_density": "normal", "window_corner_radius": 10,
            "default_browser_check": True, "banking_shield": True, "block_scareware": True, "game_mode": True, "banking_block_extensions": True, "banking_block_ai_read": True, "banking_extra_hosts": "", "threat_watch": True, "threat_auto_protect": True, "auto_update_install": True, "widevine_auto": True, "safe_graphics": False, "profile_picker_on_start": True}
for k, v in CEF_DEFAULT_OVERRIDE.items():
    if k in settings: settings[k]["def"] = v; settings[k]["kind"] = kind_of(v)
for k, dv in CEF_ONLY.items():
    settings.setdefault(k, {"key": k, "py": "", "def": dv, "kind": kind_of(dv), "ver": "cef"})
    settings[k]["def"] = dv if k not in py else settings[k]["def"]
CATS[-1][2][0][1].extend([])  # keep "Other" for leftovers
CATS.insert(-1, ("sandbox", "Sandbox (high security)", [("SPS Guard sandbox", ["sandbox_level", "sandbox_file_monitor", "sandbox_ask_new_programs", "sandbox_scrub_env", "sandbox_temp_jail", "sandbox_job_limits", "sandbox_block_child_processes", "sandbox_linux_bwrap", "sandbox_net_isolation"])]))
CATS.insert(-1, ("network", "VPN, proxy and AI", [("Proxy", ["proxy_mode", "proxy_server"]), ("SPS VPN (browser only or whole PC)", ["vpn_mode", "vpn_kill_switch", "vpn_dns_leak_protection", "vpn_auto_connect"]), ("AI assistant and helper", ["agent_enabled", "ai_url", "ai_model"])]))
CATS.insert(-1, ("sync", "Sync and extensions", [("Sync (encrypted folder)", ["sync_mode", "sync_folder", "sync_encrypt", "sync_auto"]), ("Extensions", ["extensions_enabled", "extensions_allow_store", "extensions_allow_unpacked", "extension_dev_mode", "extensions_auto_update", "pinned_extensions"])]))
CATS.insert(-1, ("print", "Printing", [("Default print settings", ["print_default_paper", "print_default_margins", "print_scale", "print_landscape", "print_background", "print_headers"])]))
CATS.insert(-1, ("persite", "Per-site settings", [("Defaults for sites with no rule", ["per_site_defaults_js", "per_site_defaults_images"])]))
CATS.insert(-1, ("banking", "Banking and safety watch", [("Banking shield", ["banking_shield", "banking_block_extensions", "banking_block_ai_read", "banking_extra_hosts"]), ("Threat watch and updates", ["threat_watch", "threat_auto_protect", "auto_update_install"])]))
CATS.insert(-1, ("defapp", "Default browser", [("System integration", ["default_browser_check"])]))
CATS.insert(5, ("anim", "Animations (every transition)", [("Transitions", ["animation_style", "animation_speed", "tab_open_animation", "tab_close_animation", "panel_slide_animation", "page_transition_animation", "ripple_effect", "icon_style", "ui_density", "window_corner_radius"])]))

placed = {}
for cid, ctitle, subs in CATS:
    for st, keys in subs:
        for k in keys:
            if k in settings and k not in placed: placed[k] = (cid, st)
for k in settings:
    if k not in placed: placed[k] = ("system", "Other")

def status(k):
    if k in LIVE: return "live"
    if k in RESTART: return "restart"
    if k in GUARD: return "guard"
    if k in UI: return "ui"
    return "saved"

out = []
for cid, ctitle, subs in CATS:
    items = []
    for st, keys in subs:
        pass
    for k, (c, s) in placed.items():
        if c == cid:
            e = settings[k]
            d = {"k": k, "py": e["py"], "t": e["kind"], "d": e["def"], "sub": s, "l": LABEL.get(k) or auto_label(k), "s": status(k)}
            if k in DESC: d["h"] = DESC[k]
            if k in CHOICES: d["o"] = CHOICES[k]
            if k in RANGE: d["r"] = RANGE[k]
            if e["ver"]: d["v"] = e["ver"]
            items.append(d)
    # keep the order given in CATS
    order = [k for st, ks in subs for k in ks]
    items.sort(key=lambda i: (order.index(i["k"]) if i["k"] in order else 9999, i["k"]))
    if items: out.append({"id": cid, "title": ctitle, "items": items})
cp_path = os.path.join(ROOT, "tools", "chrome_parity_settings.json")
if os.path.exists(cp_path):
    for cp_cat in json.load(open(cp_path, encoding="utf-8")):
        out.append(cp_cat)
total = sum(len(c["items"]) for c in out)
for c in out:
    for i in c["items"]:
        if i.get("o") and i["t"] == "str" and i["d"] not in [o[0] for o in i["o"]]: print("WARN default %r of %s is not one of its choices" % (i["d"], i["k"]))
js = "/* GENERATED by tools/gen_settings.py - do not edit. %d settings. status: live = works now, restart = works after restart, guard = injected page protection (next page load), ui = browser UI behaviour, saved = stored, not enforced yet */\nwindow.SPS_CATALOG=%s;\n" % (total, json.dumps(out, ensure_ascii=False, separators=(",", ":")))

# ── C++ whitelist ──
rows = []
for c in out:
    for i in c["items"]:
        t = {"bool": "kBool", "int": "kInt", "num": "kNum", "str": "kStr", "dict": "kJson", "list": "kJson"}[i["t"]]
        lo, hi = (i.get("r") or [0, 100000])[:2]
        ch = "|".join(str(o[0] if isinstance(o, list) else o) for o in i.get("o", [])) if i.get("o") else ""
        dv = i["d"]
        db = "true" if dv is True else "false"
        dn = repr(float(dv)) if isinstance(dv, (int, float)) and not isinstance(dv, bool) else "0"
        ds = json.dumps(dv, ensure_ascii=False) if isinstance(dv, (dict, list)) else (dv if isinstance(dv, str) else "")
        ds = ds.replace("\\", "\\\\").replace('"', '\\"')
        rows.append('  {"%s", %s, %s, %s, "%s", %s, %s, "%s"},' % (i["k"], t, lo, hi, ch.replace("\\", "\\\\").replace('"', '\\"'), db, dn, ds))
h = "// GENERATED by tools/gen_settings.py - do not edit.\n#pragma once\nnamespace sps {\nenum SettingType { kBool, kInt, kNum, kStr, kJson };\nstruct SettingDef { const char* key; SettingType type; double lo, hi; const char* choices; bool defb; double defn; const char* defs; };\nstatic const SettingDef kSettingDefs[] = {\n" + "\n".join(rows) + "\n};\nstatic const int kSettingDefCount = %d;\n}  // namespace sps\n" % total

md = ["# Settings (%d)\n" % total, "Status: **live** works at once · **restart** works after a restart · **guard** page protection injected at document start (next page load) · **ui** browser UI behaviour · **saved** stored, not enforced yet\n"]
for c in out:
    md.append("\n## %s\n" % c["title"])
    cur = None
    for i in c["items"]:
        if i["sub"] != cur: cur = i["sub"]; md.append("\n### %s\n\n| Setting | Key | Default | Status |\n|---|---|---|---|" % cur)
        md.append("| %s | `%s` | `%s` | %s |" % (i["l"], i["k"], json.dumps(i["d"]) if not isinstance(i["d"], str) else i["d"] or '""', i["s"]))
files = {"ui/assets/settings_catalog.js": js, "cpp/settings_gen.h": h, "docs/SETTINGS.md": "\n".join(md) + "\n"}
if "--check" in sys.argv:
    bad = [f for f, t in files.items() if not os.path.exists(os.path.join(ROOT, f)) or open(os.path.join(ROOT, f), encoding="utf-8").read() != t]
    if bad: sys.exit("stale generated files: %s (run python tools/gen_settings.py)" % bad)
    print("settings catalog is up to date (%d settings)" % total)
else:
    for f, t in files.items():
        os.makedirs(os.path.dirname(os.path.join(ROOT, f)), exist_ok=True)
        open(os.path.join(ROOT, f), "w", encoding="utf-8", newline="\n").write(t)
    from collections import Counter
    print(total, "settings", dict(Counter(i["s"] for c in out for i in c["items"])))
