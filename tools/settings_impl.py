"""Which settings really do something in the CEF edition, and labels / help / choices for the Settings page.
Edit this file when a setting gets wired up, then run  python tools/gen_settings.py.
status:  LIVE = applied by C++ / Chromium at once or on the next page   RESTART = command-line switch, needs a restart
         GUARD = shim injected at document start (next page load)         UI = behaviour of the HTML interface
         anything else = SAVED (stored, not enforced yet - shown honestly in the Settings page)"""

LIVE = set("""javascript load_images storage_enabled do_not_track block_third_cookies block_popups https_only secure_dns dns_over_https_url
proxy_mode proxy_server user_agent standard_font serif_font sans_serif_font fixed_font default_font_size min_font_size spell_check language
adblock adblock_cosmetic youtube_shield threat_protection threat_warnings block_referrer_header
block_geolocation_prompts block_notification_prompts block_camera_prompts block_mic_prompts block_screen_capture block_geolocation web_notifications
scan_downloads warn_executable_downloads block_double_extension_downloads ask_download_location 
trusted_download_domains 

lockdown_mode lockdown_reason lockdown_whitelist_only lockdown_whitelist lockdown_disable_js lockdown_block_all_downloads emergency_disable_webrtc emergency_force_https emergency_block_domains
clear_on_exit restore_tabs homepage tab_sleep_minutes autofill save_passwords 
block_credential_harvesting block_local_network_access
sandbox_level sandbox_file_monitor sandbox_ask_new_programs sandbox_scrub_env sandbox_temp_jail sandbox_job_limits sandbox_block_child_processes sandbox_linux_bwrap sandbox_net_isolation
vpn_mode vpn_kill_switch vpn_dns_leak_protection vpn_auto_connect vpn_conf quick_notes_floating safe_player_on safe_player_pin sync_mode sync_folder 
print_default_paper print_default_margins print_scale print_landscape print_background print_headers 
extensions_enabled extensions_allow_unpacked agent_enabled ai_url ai_model run_on_startup 
check_for_updates 
""".split())

RESTART = set("""hardware_accel flags_gpu_rasterization flags_zero_copy flags_quic_protocol flags_lazy_image_loading flags_back_forward_cache 
flags_network_quality_estimator flags_force_dark_mode flags_smooth_scrolling block_topics_api block_attribution_api block_fledge
isolate_origins emergency_disable_wasm background_mode block_port_scanning flags_reduce_ui_animations""".split())

GUARD = set("""block_scareware spoof_timezone timezone spoof_language csp_header_injection strict_csp_injection block_cryptomining block_social_trackers block_data_uri_navigation smooth_scroll auto_dark_mode_sites word_highlight auto_refresh_enabled auto_refresh_interval json_viewer csv_viewer markdown_viewer color_picker_tool text_to_speech text_to_speech_auto tts_rate speed_reader_enabled speed_reader_wpm keyboard_nav_hints link_preview block_fingerprinting block_fingerprinting_canvas block_fingerprinting_webgl block_fingerprinting_audio block_fingerprinting_fonts randomize_canvas_noise randomize_webgl_vendor
spoof_screen_resolution spoof_hardware_concurrency block_navigator_plugins block_connection_type block_battery_charging block_battery_api
block_payment_api block_midi_api block_serial_api block_bluetooth_api block_webusb block_webhid block_vr_ar_api block_idle_detection block_shared_worker block_broadcast_channel
block_file_system_api sanitize_clipboard_read block_ambient_light_sensor block_motion_sensors block_prototype_pollution suppress_tracking_pixels cookie_banner_autodismiss
custom_css custom_css_per_site page_dark_filter page_text_only_mode night_shift_enabled night_shift_intensity high_contrast large_cursor dyslexia_font focus_highlight reduce_motion
mouse_gesture scroll_to_top_btn preload_hover_links dns_prefetch js_popups plugins_enabled fullscreen insecure_content reading_mode
reader_mode_auto accessibility_font_scale """.split())

UI = set("""dark_mode follow_system_dark_mode compact_mode font_size scroll_tabs_with_wheel double_click_tab_close tab_tooltip_full_url new_tab_show_search new_tab_show_shortcuts new_tab_show_bookmarks new_tab_show_recent_history new_tab_show_recent_tabs new_tab_show_tools new_tab_show_stats new_tab_show_workspaces newtab_show_quote newtab_show_todo new_tab_wallpaper custom_shortcuts
animations dropdown_windows smooth_tab_switch theme accent_color 


custom_shortcuts
search_engine new_tab_show_search new_tab_show_shortcuts new_tab_show_bookmarks new_tab_show_recent_history
new_tab_show_recent_tabs new_tab_show_tools new_tab_show_stats new_tab_show_workspaces newtab_show_todo newtab_show_quote new_tab_wallpaper 
animation_style animation_speed tab_open_animation tab_close_animation panel_slide_animation page_transition_animation ripple_effect ui_density window_corner_radius 


reader_mode_font reading_mode_font_size reading_mode_width 

profile_isolation_strict 
popup_exceptions local_sync_what
""".split())

LABEL = {"tab_emoji_favicon": "Letter icon for pages without an icon", "newtab_show_news": "News under the search box", "newtab_news_region": "News region", "newtab_news_topic": "News topic", "newtab_most_visited": "Most visited sites as tiles", "newtab_show_greeting": "Greeting", "newtab_pinned_sites": "Pinned sites", "newtab_hidden_sites": "Hidden sites", "extensions_allow_store": "Allow Chrome Web Store installs", "newtab_classic_white": "Soft clean background", "javascript": "JavaScript", "adblock": "Ad and tracker blocker", "autofill": "Autofill", "threat_protection": "Block known phishing / malware sites",
         "youtube_shield": "YouTube ad shield", "scan_downloads": "Scan downloads before saving", "secure_dns": "Secure DNS (DNS over HTTPS)", "homepage": "Home page address",
         "https_only": "Upgrade to https", "block_third_cookies": "Block third-party cookies", "lockdown_mode": "LOCKDOWN MODE",
         "lockdown_whitelist_only": "Lockdown: allow only the whitelist", "lockdown_whitelist": "Lockdown whitelist (one site per line)",
         "emergency_block_domains": "Emergency block list (one site per line)", "trusted_download_domains": "Trusted download sites (one per line)",
         "sandbox_level": "Sandbox level", "vpn_mode": "VPN mode", "sync_mode": "Sync mode", "proxy_mode": "Proxy", "proxy_server": "Proxy address (host:port or socks5://host:port)",
         "user_agent": "User agent", "language": "Language", "animation_style": "Animation style", "animation_speed": "Animation speed"}
# Batch A: security settings now enforced by the browser (see cpp/shell_policy.cc, cpp/app.cc, ui/assets/guard.js)
LIVE |= set("""xss_auditing local_remote_access block_top_level_redirect tracking_protection block_third_cookies_incognito block_etag_tracking breach_check
https_upgrade_strict hsts_preload_check certificate_errors certificate_transparency block_mixed_audio_video sandbox_untrusted_sites quiet_notification_ui
force_safe_search error_pages custom_error_pages filter_auto_update extension_sandbox""".split())
RESTART |= set("""total_cookie_protection block_autoplay_video block_autoplay_audio caret_browsing screen_reader_mode flags_webrtc_h264 widevine_cdm_path""".split())
GUARD |= set("""block_autoplay_video block_autoplay_audio block_iframe_sandbox_escape content_security_audit middle_click_new_tab overscroll_navigation""".split())


# Batch B: downloads (cpp/shell_downloads.cc; open_pdf_in_browser is a browser preference)
LIVE |= set("""download_path max_concurrent_downloads auto_open_download_folder_after_save download_progress_in_title open_pdf_in_browser auto_open_types
fast_download_scanning scan_archives_before_saving skip_safe_file_deep_scan max_download_scan_mb download_scan_sample_kb ask_before_large_downloads
large_download_warning_mb allow_trusted_download_domains keep_download_scan_log block_unknown_executable_sources quarantine_blocked_downloads block_insecure_downloads""".split())

# Batch C: search / start / new tab / autofill / per-site defaults
LIVE |= set("""custom_search_engines search_shortcuts search_suggestions multi_search startup_page restore_last_workspace save_last_workspace always_on_top auto_translate_offer
address_autofill_enabled form_autofill save_form_data auto_signin website_password_gen new_tab_page newtab_show_weather_widget newtab_weather_city newtab_classic_white
newtab_nature_bg newtab_nature_style custom_new_tab_html newtab_show_greeting newtab_most_visited newtab_pinned_sites newtab_hidden_sites newtab_show_news newtab_news_region newtab_news_topic extensions_allow_store per_site_defaults_js per_site_defaults_images notify_blocked""".split())
GUARD |= set("""auto_translate_offer address_autofill_enabled form_autofill save_form_data website_password_gen""".split())
UI |= set("""instant_answers voice_search address_suggestions icon_style""".split())

# Batch D: appearance, tabs, zoom, side bar, status bar, toolbar
LIVE |= set("""custom_theme zoom_factor page_zoom_step per_site_zoom vertical_tabs tab_position sidebar_visible sidebar_width sidebar_bookmarks_tree show_bookmarks_bar show_status_bar
show_tab_count immersive_fullscreen toolbar_customizable extensions_toolbar_visible ext_toolbar_overflow focus_mode split_view_enabled touch_mode enable_tab_groups tab_grouping_auto
tab_emoji_favicon tab_preview_hover tab_audio_indicator tab_audio_waveform color_per_tab open_links_in_background open_bookmarks_in_background confirm_before_close confirm_on_form_close
confirm_bulk_tab_actions close_duplicate_keep_active bulk_reload_skips_about_pages tab_sort_ignores_prefix_icons copy_tabs_include_incognito clipboard_multi_url_open_limit
markdown_export_include_titles auto_bookmark_folder_prefix url_bar_show_etld smart_paste_url omnibox_calculator unit_converter emoji_picker shortcuts_cheatsheet pinned_extensions""".split())
UI |= set("""custom_theme vertical_tabs tab_position sidebar_visible sidebar_width sidebar_bookmarks_tree show_bookmarks_bar show_status_bar show_tab_count toolbar_customizable
extensions_toolbar_visible ext_toolbar_overflow touch_mode enable_tab_groups tab_emoji_favicon tab_preview_hover tab_audio_indicator tab_audio_waveform color_per_tab
open_bookmarks_in_background confirm_bulk_tab_actions url_bar_show_etld smart_paste_url omnibox_calculator unit_converter emoji_picker shortcuts_cheatsheet pinned_extensions
split_view_enabled""".split())
GUARD |= set("confirm_on_form_close".split())

DESC = {
 "javascript": "Off = pages cannot run scripts (many sites break). Per-site rules override this.", "load_images": "Off = text-only pages. Per-site rules override this.",
 "lockdown_mode": "Emergency switch. Turns on every lockdown rule below and shows a red banner.", "lockdown_whitelist_only": "Only the sites in the whitelist can load while lockdown is on.",
 "lockdown_disable_js": "No page can run JavaScript while lockdown is on.", "lockdown_block_all_downloads": "No file can be saved while lockdown is on.",
 "emergency_disable_webrtc": "Stops WebRTC from revealing your real IP address.", "emergency_disable_wasm": "Removes WebAssembly (restart needed).",
 "emergency_force_https": "Every http address is upgraded to https; plain http is refused.", "emergency_block_domains": "These sites (and their sub-sites) never load.",
 "adblock": "Blocks ads and trackers on every website using filter lists plus built-in rules.", "adblock_cosmetic": "Also hides empty ad boxes left behind on pages.",
 "youtube_shield": "Removes video ads on YouTube without slowing the page.", "tracking_protection": "Blocks known trackers (analytics, social buttons).",
 "block_cryptomining": "Blocks in-page crypto miners.", "block_social_trackers": "Blocks Facebook/Twitter/LinkedIn tracking pixels and widgets.",
 "sandbox_level": "Standard = Chromium sandbox. High = adds Job Object / bubblewrap, clean environment, private temp folder. Paranoid = no child programs, no network outside the browser's own.",
 "sandbox_file_monitor": "Warns when the browser creates a NEW program or script outside its own folders.", "vpn_mode": "Browser only = just SPS Browser goes through your own SOCKS5/HTTP proxy, WireGuard file or Tor (manage servers in the SPS VPN panel above). Whole PC = needs the free WireGuard app; the browser cannot create one itself.",
 "vpn_kill_switch": "If the VPN drops (or cannot start) the browser has no internet at all instead of silently using your own address.", "vpn_auto_connect": "Connects to the best working server when the browser starts; with the kill switch on, nothing loads until it is connected.", "vpn_dns_leak_protection": "Browser-only VPN: names are looked up by the VPN server, WebRTC cannot go around it, and the browser does not pre-resolve or use its own secure-DNS server.",
 "sync_mode": "Encrypted copy of bookmarks, history, settings and passwords in a folder you choose (OneDrive, Dropbox, Syncthing ...).",
 "block_fingerprinting": "Master switch for the canvas / WebGL / audio / font shims below.", "scan_downloads": "Checks name and type before saving; programs get a warning first.",
 "animation_style": "How menus, tabs and panels move.", "animation_speed": "1 = normal. Lower is faster."}
CHOICES = {
 "search_engine": [["https://www.google.com/search?q=", "Google"], ["https://duckduckgo.com/?q=", "DuckDuckGo"], ["https://www.bing.com/search?q=", "Bing"], ["https://search.brave.com/search?q=", "Brave Search"], ["https://www.startpage.com/do/search?q=", "Startpage"], ["https://www.ecosia.org/search?q=", "Ecosia"]],
 "user_agent": [["Default", "Default (this browser)"], ["chrome-win", "Chrome on Windows"], ["chrome-mac", "Chrome on macOS"], ["chrome-linux", "Chrome on Linux"], ["firefox", "Firefox on Windows"], ["safari-ios", "Safari on iPhone"], ["android", "Chrome on Android"]],
 "startup_page": [["home", "New tab page"], ["last", "Continue where I left off"], ["homepage", "My home page"]],
 "tab_position": [["top", "Top"], ["left", "Left (vertical tabs)"]],
 "new_tab_page": [["speed_dial", "Speed dial"], ["blank", "Blank"], ["custom", "My own page (see Custom new tab HTML)"]],
 "theme": [["SPS Light", "SPS Light"], ["SPS Dark", "SPS Dark"], ["Midnight", "Midnight"], ["Forest", "Forest"], ["Sunset", "Sunset"], ["Ocean", "Ocean"], ["Rose", "Rose"], ["Violet", "Violet"], ["Graphite", "Graphite"], ["Mint", "Mint"], ["Gold", "Gold"], ["Paper", "Paper"], ["Custom", "My own theme (colours chosen in sps://controls#themes)"]],
 "screenshot_format": [["png", "PNG"], ["jpeg", "JPEG"]], "devtools_theme": [["dark", "Dark"], ["light", "Light"]], "devtools_dock": [["bottom", "Bottom"], ["right", "Right"], ["undocked", "Separate window"]],
 "newtab_news_region": [["US:en", "United States (English)"], ["GB:en", "United Kingdom (English)"], ["IN:en", "India (English)"], ["IN:hi", "India (Hindi)"], ["BD:bn", "Bangladesh (Bengali)"], ["CA:en", "Canada (English)"], ["AU:en", "Australia (English)"], ["DE:de", "Germany (German)"], ["FR:fr", "France (French)"], ["ES:es", "Spain (Spanish)"], ["BR:pt-419", "Brazil (Portuguese)"], ["JP:ja", "Japan (Japanese)"]], "newtab_news_topic": [["top", "Top stories"], ["world", "World"], ["nation", "Nation"], ["business", "Business"], ["technology", "Technology"], ["entertainment", "Entertainment"], ["sports", "Sports"], ["science", "Science"], ["health", "Health"]], "newtab_nature_style": [["forest", "Forest"], ["ocean", "Ocean"], ["mountains", "Mountains"], ["aurora", "Aurora"], ["sakura", "Sakura"], ["sunset", "Sunset"], ["desert", "Desert"], ["arctic", "Arctic"]], "update_channel": [["Stable", "Stable"], ["Beta", "Beta"]],
 "proxy_mode": [["system", "Use the system proxy"], ["direct", "No proxy"], ["manual", "Manual proxy"], ["tor", "Tor (needs Tor running on 127.0.0.1:9050)"]],
 "sandbox_level": [["standard", "Standard"], ["high", "High (recommended)"], ["paranoid", "Paranoid"]],
 "vpn_mode": [["off", "Off"], ["browser", "Browser only (proxy / Tor)"], ["wireguard", "Whole PC (WireGuard app)"]],
 "sync_mode": [["off", "Off"], ["folder", "Encrypted folder"]],
 "animation_style": [["smooth", "Smooth"], ["snappy", "Snappy"], ["bouncy", "Bouncy"], ["fade", "Fade only"], ["none", "None"]],
 "icon_style": [["outline", "Outline"], ["filled", "Filled"]], "ui_density": [["compact", "Compact"], ["normal", "Normal"], ["roomy", "Roomy"]],
 "print_default_paper": [["A4", "A4"], ["A3", "A3"], ["A5", "A5"], ["Letter", "Letter"], ["Legal", "Legal"], ["Tabloid", "Tabloid"]],
 "print_default_margins": [["default", "Default"], ["none", "None"], ["minimum", "Minimum"], ["custom", "Custom"]],
 "local_sync_what": [["bookmarks,passwords,history,settings", "Everything"], ["bookmarks,settings", "Bookmarks and settings"], ["bookmarks", "Bookmarks only"]],
 "language": [["en", "English"], ["bn", "বাংলা"], ["hi", "हिन्दी"], ["es", "Español"], ["fr", "Français"], ["de", "Deutsch"], ["pt", "Português"], ["ru", "Русский"], ["ar", "العربية"], ["zh-CN", "中文"], ["ja", "日本語"]],
}
RANGE = {"animation_speed": [0.25, 3.0], "window_corner_radius": [0, 24], "print_scale": [10, 200], "tab_sleep_minutes": [0, 1440], "tab_memory_limit": [0, 1440],
         "max_concurrent_downloads": [1, 16], "history_retention_days": [0, 3650], "hang_timeout_seconds": [10, 600], "memory_watchdog_limit_mb": [0, 262144], "max_download_scan_mb": [1, 4096], "large_download_warning_mb": [1, 100000],
         "download_scan_sample_kb": [1, 65536], "default_font_size": [0, 72], "min_font_size": [0, 72], "font_size": [8, 40], "night_shift_intensity": [0, 100], "tts_rate": [0.25, 4],
         "speed_reader_wpm": [60, 1500], "reading_mode_width": [300, 1600], "reading_mode_font_size": [10, 40], "clipboard_history_max": [1, 200], "sidebar_width": [160, 600],
         "zoom_factor": [0.25, 5.0], "accessibility_font_scale": [0.5, 3.0], "page_zoom_step": [1, 50], "local_sync_interval_min": [1, 1440], "clipboard_multi_url_open_limit": [1, 200]}

DESC.update({
 "xss_auditing": "Refuses a page when its address carries a script that would run inside the page.",
 "local_remote_access": "Stops public sites from reaching devices on your own network or this computer.",
 "block_top_level_redirect": "Blocks a site from sending the whole tab elsewhere unless you clicked.",
 "tracking_protection": "Applies the tracker lists even when the ad blocker is off.",
 "block_third_cookies_incognito": "Private windows never accept third-party cookies.",
 "block_etag_tracking": "Third-party requests do not send cache validators that can be used as an identifier.",
 "breach_check": "Checks saved passwords against known leaks. Only the first 5 characters of a hash leave this computer.",
 "https_upgrade_strict": "If the https version of a site fails, show a warning instead of falling back to http.",
 "hsts_preload_check": "Remembers sites that demand https and upgrades later visits.",
 "certificate_errors": "On = continue past certificate errors without asking. Leave off for safety.",
 "certificate_transparency": "Off = accept certificates that lack public transparency records.",
 "block_mixed_audio_video": "Blocks http audio and video inside https pages.",
 "sandbox_untrusted_sites": "Pages flagged as risky get no permissions, downloads or pop-ups.",
 "quiet_notification_ui": "Notification requests are refused quietly with a small message.",
 "force_safe_search": "Adds SafeSearch to search engines even when the Safe video player is off.",
 "error_pages": "Off = a failed page stays blank instead of showing an explanation.",
 "custom_error_pages": "Use the SPS error pages with help for each kind of failure.",
 "filter_auto_update": "Refresh the filter lists automatically.",
 "extension_sandbox": "Extension scripts cannot read cookies, page storage or the browser bridge.",
 "total_cookie_protection": "Partitions storage per site so trackers cannot follow you (restart).",
 "block_autoplay_video": "Videos do not start by themselves.", "block_autoplay_audio": "Audio does not start by itself.",
 "block_iframe_sandbox_escape": "Stops frames from removing their own sandbox attribute.",
 "content_security_audit": "Records content-policy violations in the security log.",
 "middle_click_new_tab": "Off = middle click does nothing on links.", "overscroll_navigation": "Two-finger swipe goes back and forward.",
 "caret_browsing": "Move a text cursor on any page with the keyboard (restart).", "screen_reader_mode": "Turns on page accessibility for screen readers (restart).",
 "flags_webrtc_h264": "Allows H.264 in WebRTC calls (restart).", "widevine_cdm_path": "Folder of the Widevine module for protected video (restart).",
})

DESC.update({
 "download_path": "Folder where downloads are saved (used when the save dialog is off, and as the dialog's starting folder).",
 "max_concurrent_downloads": "More downloads than this wait in line and start when one finishes.",
 "auto_open_download_folder_after_save": "Show the file in its folder when a download finishes.",
 "download_progress_in_title": "Show the progress of the running download in the window title.",
 "open_pdf_in_browser": "Off = PDF files are saved instead of opening in a tab (restart not needed).",
 "auto_open_types": "File types opened automatically after a clean download, for example [\"pdf\",\"png\"]. Programs are never opened.",
 "fast_download_scanning": "Only deep-scan risky files. Off = scan most downloads.",
 "scan_archives_before_saving": "Look inside zip files for programs and unsafe paths.",
 "skip_safe_file_deep_scan": "Pictures, media and plain documents skip the deep scan when fast scanning is off.",
 "max_download_scan_mb": "Files larger than this skip the deep scan when fast scanning is on.",
 "download_scan_sample_kb": "How much of the start of a file the content scan reads.",
 "ask_before_large_downloads": "Ask before saving a file larger than the size below.",
 "large_download_warning_mb": "Size in MB that triggers the question above.",
 "allow_trusted_download_domains": "Files from the trusted download sites are not scanned and may be programs.",
 "keep_download_scan_log": "Write every scan result to download_scan_log.txt in the data folder.",
 "block_unknown_executable_sources": "Programs can only be downloaded from your trusted download sites.",
 "quarantine_blocked_downloads": "Keep a flagged file under a harmless name in the quarantine folder instead of deleting it.",
 "block_insecure_downloads": "Refuse downloads that would travel over plain http.",
})

DESC.update({
 "custom_search_engines": "Your own search engines as {\"name\": \"https://site/search?q=%s\"}. Type the name or its shortcut, a space, then your search.",
 "search_shortcuts": "Short keywords for your engines as {\"engine name\": \"keyword\"}, for example {\"Wiki\": \"w\"}.",
 "instant_answers": "Show answers (maths, unit conversions) while you type in the address bar.", "voice_search": "Show the microphone button in the address bar.",
 "address_suggestions": "Suggest bookmarks and history while you type.", "search_suggestions": "Ask your search engine for suggestions while you type (it sees what you type; never in private tabs).",
 "multi_search": "Type several searches separated by ' | ' and each opens in its own tab.", "startup_page": "What opens when the browser starts.",
 "restore_last_workspace": "On start, open the pages of the workspace saved at the last exit.", "save_last_workspace": "At exit, save the open pages as the workspace 'Last session'.",
 "always_on_top": "Keep the browser window above other windows.", "auto_translate_offer": "Offer to translate a page written in another language (the address goes to Google Translate if you accept).",
 "address_autofill_enabled": "Remember and suggest name, email, phone and address fields.", "form_autofill": "Suggest saved entries when you click a form field.",
 "save_form_data": "Remember what you type into ordinary forms (never passwords, cards or codes; never in private tabs).",
 "auto_signin": "Sign in by itself on sites that have exactly one saved login.", "website_password_gen": "Offer a strong password when a page asks you to create one.",
 "icon_style": "Outline or softly filled icons.", "new_tab_page": "What a new tab shows.",
 "newtab_show_news": "Show Google News headlines under the search box (the news address is contacted only on a normal tab, never on a private tab).", "newtab_news_region": "Country and language of the headlines.", "newtab_news_topic": "Which headlines to show.", "newtab_show_greeting": "Show a greeting (good morning ...) under the logo.", "newtab_most_visited": "Fill the shortcut tiles with the sites you visit most. Pinned sites always come first.", "newtab_pinned_sites": "Sites pinned as tiles (title and address). Add and remove them with the Add shortcut tile on the new tab.", "newtab_hidden_sites": "Most-visited sites you hid from the tiles.", "extensions_allow_store": "Install extensions straight from the Chrome Web Store (a link or an id) and from .zip / .crx files.", "tab_emoji_favicon": "Pages without an icon get a small letter icon (or a globe when there is no site name).", "newtab_show_weather_widget": "Show the weather at the top right of the new tab (the city is sent to open-meteo.com). Click it to open the full forecast in a new tab.", "newtab_weather_city": "City for the weather widget.",
 "newtab_classic_white": "Soft clean background that follows your theme and dark mode. Turn off to use the nature background.", "newtab_nature_bg": "Nature colours behind the new tab.", "newtab_nature_style": "Which nature background.",
 "custom_new_tab_html": "HTML text, or the path of a local .html file, shown when 'My own page' is chosen. It runs in a sandbox.",
 "per_site_defaults_js": "A new per-site rule starts with JavaScript allowed (off = blocked).", "per_site_defaults_images": "A new per-site rule starts with images allowed (off = blocked).",
 "notify_blocked": "Show a message the first time something is blocked on a page.",
})

DESC.update({
 "custom_theme": "Your own colours as {\"surface\":\"#ffffff\",\"bar\":\"#f1f3f4\",\"text\":\"#202124\",\"accent\":\"#1a73e8\"}; any of surface, bar, text, muted, line, accent.",
 "zoom_factor": "Zoom for every page that has no zoom of its own (1.0 = 100%).", "page_zoom_step": "How many percent one zoom key press changes.",
 "per_site_zoom": "Zoom for chosen sites as {\"example.com\": 1.25}. Zoom you set with the keys on a site wins.",
 "vertical_tabs": "Show the tabs in a column on the left instead of a strip on top.", "tab_position": "top, or bottom = the tab strip sits under the toolbar.",
 "sidebar_visible": "Allow the side bar (needed for vertical tabs).", "sidebar_width": "Width of the side bar in pixels.", "sidebar_bookmarks_tree": "Show bookmarks and folders in the side bar.",
 "show_bookmarks_bar": "Show your bookmarks in a bar under the toolbar.", "show_status_bar": "Show the status bar at the bottom (link under the mouse, tab count, blocked count).",
 "show_tab_count": "Show the number of open tabs; click it to search tabs.", "immersive_fullscreen": "Full screen (F11) hides the toolbar. Off keeps it.",
 "toolbar_customizable": "Right-click the toolbar to choose which buttons show.", "extensions_toolbar_visible": "Show the extensions button and pinned extensions in the toolbar.",
 "ext_toolbar_overflow": "Only pinned extensions show in the toolbar; the rest are in the extensions menu.", "focus_mode": "Hide the toolbar, tabs and panels. Ctrl+Shift+F brings them back.",
 "split_view_enabled": "Allow two tabs side by side (tab menu, Show next to this tab).", "touch_mode": "Bigger buttons and menu rows for touch screens.",
 "enable_tab_groups": "Allow named, coloured tab groups.", "tab_grouping_auto": "Tabs of the same site are grouped automatically.", "tab_emoji_favicon": "Pages without an icon get a small emoji.",
 "tab_preview_hover": "Hover over a tab for a card with its title and address.", "tab_audio_indicator": "Show which tab is playing sound.", "tab_audio_waveform": "Animate the sound indicator.",
 "color_per_tab": "Each site gets its own colour line on its tab.", "open_links_in_background": "Links that open a new tab do not switch to it.", "open_bookmarks_in_background": "Bookmarks from the bookmarks bar and side bar open in a background tab.",
 "confirm_before_close": "Ask before closing the browser with several tabs open.", "confirm_on_form_close": "Ask before closing a tab that has typed-in form text.", "confirm_bulk_tab_actions": "Ask before closing or moving many selected tabs.",
 "close_duplicate_keep_active": "'Close duplicate tabs' keeps the tab you are on.", "bulk_reload_skips_about_pages": "'Reload all' leaves SPS pages and about: pages alone.",
 "tab_sort_ignores_prefix_icons": "Sorting by title skips emoji and symbols at the start.", "copy_tabs_include_incognito": "Copying tab addresses also copies private tabs.",
 "clipboard_multi_url_open_limit": "Most pages opened at once from 'Open links from the clipboard'.", "markdown_export_include_titles": "Copied Markdown lists use [title](address); off = just the address.",
 "auto_bookmark_folder_prefix": "Folder name used when you bookmark several tabs at once (the date is added).", "url_bar_show_etld": "Highlight the main domain in the address bar.",
 "smart_paste_url": "Pasted addresses lose tracking parameters.", "omnibox_calculator": "Maths in the address bar.", "unit_converter": "Unit conversion in the address bar.",
 "emoji_picker": "Type :name in the address bar to find an emoji.", "shortcuts_cheatsheet": "Type ? in the address bar for the shortcut list.", "pinned_extensions": "Extensions shown in the toolbar, as a list of ids.",
 "default_qr_service": "Kept only so old settings files load. QR codes are made on this computer and never sent to a service.",
})

# ---- Batch 2: performance, recovery, tools (cpp/shell_perf.cc and the UI) ----
LIVE |= set("""memory_watchdog memory_watchdog_limit_mb tab_sleep_enabled tab_memory_limit memory_saver energy_saver wake_lock performance_monitor task_manager_enabled auto_restart_on_hang hang_timeout_seconds
auto_restart_on_lag auto_recover_crashed_tabs tab_restore_on_crash session_auto_save history_retention_days local_sync_enabled local_sync_interval_min sync_auto sync_encrypt
screenshot_tool_v2 screenshot_format screenshot_include_scrolled enable_pip devtools_theme devtools_dock update_channel send_usage_stats work_domains is_work_profile extension_dev_mode""".split())
UI |= set("""clipboard_history_enabled clipboard_history_max default_qr_service profile_display_name""".split())
DESC.update({
 "tab_sleep_enabled": "Background tabs go to sleep after the 'Tab memory limit' minutes (the tab sleep setting below wins when it is set).",
 "tab_memory_limit": "Minutes a background tab may stay unused before it sleeps (used by Memory saver and Tab sleep).",
 "memory_saver": "Puts tabs you have not used for a while to sleep to free memory. Pinned tabs and tabs playing sound stay awake.",
 "energy_saver": "Freezes background tabs so their timers and scripts stop; the tab in front and tabs playing sound keep running.",
 "wake_lock": "Keeps the computer from going to sleep while the browser is open (Windows, and Linux with systemd).",
 "performance_monitor": "Shows memory use over time on the task manager page (sps://tasks).",
 "task_manager_enabled": "Allows the task manager page: all tabs, their state, sleep and end buttons, memory and the error log.",
 "auto_restart_on_hang": "Reloads the front page when it does not answer for the time below.",
 "pages_in_dropdown": "Open our own pages (themes, help, tools) as a drop-down under the toolbar instead of a new tab.",
 "custom_titlebar": "Put the window buttons (minimise, maximise, close) in the tab strip like Chrome. Turn off to get the normal Windows title bar again.",
 "memory_watchdog": "When the browser (with its AI engine) uses too much memory for this computer, it restarts itself and brings the same tabs back, in the same profile.",
 "memory_watchdog_limit_mb": "Memory limit in MB. 0 = automatic, worked out from the RAM of this computer.",
 "hang_timeout_seconds": "Seconds a page may stay silent before it counts as hung (5 to 600).",
 "auto_restart_on_lag": "Reloads the front page when it answers very slowly three times in a row.",
 "auto_recover_crashed_tabs": "When a tab crashes it is reloaded at once; the crash is written to the error log.",
 "tab_restore_on_crash": "After an unclean exit (crash, power loss) the open tabs of the last session come back.",
 "session_auto_save": "Saves the list of open tabs every few seconds, not only when you quit.",
 "history_retention_days": "History older than this many days is deleted (0 = keep everything).",
 "local_sync_enabled": "Allows automatic upload to the sync folder (also needs Auto sync and the passphrase typed once this session).",
 "local_sync_interval_min": "Minutes between automatic uploads to the sync folder.",
 "sync_auto": "Uploads to the sync folder by itself. The passphrase stays in memory only and must be typed once per session.",
 "sync_encrypt": "Always on: the sync file is always encrypted with your passphrase and cannot be written in plain text.",
 "screenshot_tool_v2": "On = choose the picture format and capture the whole page. Off = a plain PNG of what you see.",
 "screenshot_format": "Picture format of screenshots.", "screenshot_include_scrolled": "Capture the whole page, not only the visible part (up to 16000 px high).",
 "enable_pip": "Allows picture-in-picture for the biggest video on the page (menu or palette: Picture-in-picture).",
 "devtools_theme": "Look of DevTools: system, light or dark (applies the next time DevTools opens).", "devtools_dock": "Where DevTools sits: bottom, right, left or undocked (the engine may keep its own choice in a separate window).",
 "update_channel": "stable or beta. Beta reads the beta update list; both lists are signed by the maintainer.",
 "send_usage_stats": "Only counts sessions and active minutes in a local file. Nothing is ever sent anywhere.",
 "work_domains": "Sites that belong to work. Opening one outside a work profile shows a hint.", "is_work_profile": "Marks this profile as the work profile.",
 "extension_dev_mode": "Shows Reload and Manifest buttons for folder extensions in the extension manager.",
 "clipboard_history_enabled": "Remembers what you copy while the browser is in front (memory only, never from private tabs). Open it from the menu.",
 "clipboard_history_max": "How many copied items are remembered.",
 "default_qr_service": "Kept only so old settings files load. QR codes are made on this computer and never sent to a service.",
 "profile_display_name": "Name used in the greeting on the new tab page.",
})

LIVE |= set("""default_browser_check""".split())
DESC.update({"default_browser_check": "Once, a few seconds after the first start, a slim bar offers to make SPS Browser your default browser (only when it is not already)."})
LABEL["default_browser_check"] = "Ask to make SPS Browser the default browser"
LIVE |= {"extensions_auto_update"}
DESC["extensions_auto_update"] = "About a minute after start, extensions from the Chrome Web Store are checked for a newer version and updated. The Extensions page also has a Check for updates button."
LABEL["extensions_auto_update"] = "Update store extensions automatically"
LIVE |= {"profile_picker_on_start"}
DESC["profile_picker_on_start"] = "When you have more than one profile, show the profile cards first when the browser starts (like Chrome); the browser then opens in the profile you pick."
LABEL["profile_picker_on_start"] = "Show the profile picker at start"
RESTART |= {"safe_graphics", "custom_titlebar"}
LIVE |= {"pages_in_dropdown"}
DESC["safe_graphics"] = "Draws pages with the processor and switches the graphics card off. Use it when windows turn black or flicker after a driver problem. Needs a restart."
LABEL["safe_graphics"] = "Safe graphics mode (no GPU)"
LIVE |= {"language"}
UI |= {"reduce_motion"}
CHOICES["language"] = [["auto", "Same as the system"], ["en", "English"], ["bn,en", "Bengali"], ["hi,en", "Hindi"], ["es,en", "Spanish"], ["fr,en", "French"], ["de,en", "German"], ["pt-BR,pt,en", "Portuguese (Brazil)"], ["ru,en", "Russian"], ["ar,en", "Arabic"], ["ja,en", "Japanese"], ["zh-CN,zh,en", "Chinese (Simplified)"], ["ko,en", "Korean"], ["tr,en", "Turkish"], ["id,en", "Indonesian"]]
LABEL["language"] = "Preferred languages of web pages"
DESC["language"] = "Sent to web sites as the languages you read (Accept-Language), so they show you the right one. Applies to new page loads."
LABEL["reduce_motion"] = "Reduce motion"
DESC["reduce_motion"] = "Switches the browser's own animations off (tabs, panels, hover effects, page transitions) for people who get dizzy from motion."
RESTART |= {"widevine_auto"}
LABEL["widevine_auto"] = "Play protected video (Netflix, Disney+) with the Widevine of Chrome or Edge"
DESC["widevine_auto"] = "If Chrome, Edge or Brave is installed, SPS Browser uses the Widevine module they already keep on this computer. Nothing is copied. Needs a restart."
LIVE |= {"banking_shield", "banking_block_extensions", "banking_block_ai_read", "banking_extra_hosts", "threat_watch", "threat_auto_protect", "auto_update_install"}
LABEL.update({"banking_shield": "Banking shield", "banking_block_extensions": "No extensions on bank pages", "banking_block_ai_read": "The AI may not read bank pages", "banking_extra_hosts": "My own bank sites (one per line)",
  "threat_watch": "Daily watch for attacks on the web engine", "threat_auto_protect": "Switch off risky features while an attack is active", "auto_update_install": "Install updates automatically"})
DESC.update({"banking_shield": "On bank and payment sites: certificate errors can never be bypassed, extension code is not run and the AI cannot read the page. A note tells you when it is active.",
  "banking_block_extensions": "Extensions and user scripts are not run on bank pages (a bad extension is the most common way to steal a bank login).",
  "banking_block_ai_read": "The AI assistant gets an error instead of the text of a bank page.",
  "banking_extra_hosts": "Sites that should get the same protection although they are not recognised as banks. Write one site per line, for example mybank.example.",
  "threat_watch": "Once a day SPS Browser reads the public Chrome release notes. If attackers are using a hole that your engine version does not yet have the fix for, you are told.",
  "threat_auto_protect": "While such an attack is active, WebAssembly and new extension installs are switched off and the script engine restarts in a safer mode. Everything is given back after the engine is updated.",
  "auto_update_install": "A new version is downloaded in the background, checked against the signed notice, and installed silently when you close the browser."})
LIVE |= {"game_mode"}
LABEL.update({"block_scareware": "Block fake virus and support-scam pages", "game_mode": "Game mode (sleep background tabs while a game runs)"})
DESC.update({"block_scareware": "Covers pages that claim your computer is infected and push you to call a number, with a warning and a Leave button, and leaves full screen.", "game_mode": "On Windows, when a full-screen game or app runs, background tabs are frozen so the game gets the processor and memory. They wake up when it ends."})


# V50 Free Browser Feature Parity Suite
GUARD |= set("""security_level tracking_prevention_preset window_letterboxing de_amp_links wayback_404_prompt duck_player_youtube spatial_navigation web_shader_preset""".split())
UI |= set("""forgetful_browsing private_pin_lock workspaces_enabled auto_archive_tabs_hours tab_peek_enabled two_level_tab_stacks web_panels_enabled ui_sound_effects ui_sound_volume panic_button_hotkey newtab_live_wallpaper newtab_dashboard_widgets memory_saver_mode efficiency_mode cpu_limiter_pct ram_limiter_mb net_limiter_kbps kids_mode_enabled""".split())
LABEL.update({
    "security_level": "Security level (Tor-style presets)",
    "tracking_prevention_preset": "Tracking prevention preset",
    "window_letterboxing": "Window letterboxing (anti-fingerprinting margins)",
    "de_amp_links": "De-AMP and unwrap redirect tracking links",
    "wayback_404_prompt": "Offer Wayback Machine archive on 404 dead pages",
    "forgetful_browsing": "Forgetful browsing (auto-clear site data when last tab closes)",
    "duck_player_youtube": "Offer clean distraction-free YouTube player",
    "private_pin_lock": "Require PIN lock to open Private tabs",
    "workspaces_enabled": "Enable Workspaces switcher",
    "auto_archive_tabs_hours": "Auto-archive inactive tabs (hours, 0 = off)",
    "spatial_navigation": "Spatial navigation (Shift + Arrow keys between links)",
    "tab_peek_enabled": "Peek link preview modal (Alt + Click)",
    "two_level_tab_stacks": "Two-level tab stacks for active tab groups",
    "web_panels_enabled": "Show Web Panels sidebar (Messengers, Music, Custom sites)",
    "ui_sound_effects": "Browser UI sound effects",
    "ui_sound_volume": "UI sound volume (%)",
    "web_shader_preset": "Real-time page shader filter",
    "panic_button_hotkey": "Panic button hotkey (instant mute + safe tab)",
    "newtab_live_wallpaper": "New-tab animated live wallpaper",
    "newtab_dashboard_widgets": "Show modular dashboard widgets on New Tab",
    "memory_saver_mode": "Memory Saver intensity",
    "efficiency_mode": "Efficiency / Battery Saver profile",
    "cpu_limiter_pct": "CPU usage limiter (%, 0 = unlimited)",
    "ram_limiter_mb": "RAM usage soft limiter (MB, 0 = unlimited)",
    "net_limiter_kbps": "Network throttling limiter (KB/s, 0 = unlimited)",
    "kids_mode_enabled": "Kids Mode (PIN-locked SafeSearch & child-safe filter)",
})
DESC.update({
    "security_level": "Standard keeps full compatibility; Safer disables WebGL/WebRTC and remote fonts; Safest blocks canvas/audio/SVG fingerprinting and non-HTTPS scripts.",
    "tracking_prevention_preset": "Basic, Balanced, or Strict tracker and third-party storage blocking preset.",
    "window_letterboxing": "Adds neutral margins rounding the viewport to 100px/200px steps so sites cannot fingerprint your exact screen or window size.",
    "de_amp_links": "Automatically rewrites Google AMP links to canonical URLs and strips redirect wrappers like google.com/url or l.facebook.com.",
    "wayback_404_prompt": "Shows a one-click banner on 404/Not Found pages to view an archived copy on the Internet Archive Wayback Machine.",
    "forgetful_browsing": "Clears cookies and local storage for a domain as soon as you close its last open tab.",
    "duck_player_youtube": "Shows a button on YouTube watch pages to open the video in a clean privacy-enhanced embed without comments or sidebar clutter.",
    "private_pin_lock": "Locks Private mode and the password vault behind a local PIN.",
    "workspaces_enabled": "Group tabs into named project Workspaces (Default, Work, Study, Personal, or custom).",
    "auto_archive_tabs_hours": "Automatically moves inactive tabs to the Archived Tabs drawer after this many hours (0 disables).",
    "spatial_navigation": "Use Shift + Arrow keys to jump focus directionally between links and buttons on any webpage.",
    "tab_peek_enabled": "Hold Alt and click any link to preview it in a floating Peek modal before opening a full tab.",
    "two_level_tab_stacks": "Displays a second sub-tab row for tabs inside the currently active group.",
    "web_panels_enabled": "Pin messengers, music players, AI chat, or any custom URL into the collapsible Web Panels sidebar.",
    "ui_sound_effects": "Plays subtle synthesized Web Audio clicks and swooshes for tab actions and typing.",
    "ui_sound_volume": "Volume level (0-100%) for synthesized browser UI sound effects.",
    "web_shader_preset": "Applies a real-time GPU CSS/SVG visual filter across all pages (CRT scanlines, blue-light filter, high contrast, cinema vignette, or RGX sharpen).",
    "panic_button_hotkey": "Pressing this key (default F12) immediately mutes all media, hides active tabs behind a safe New Tab, and restores them on second press.",
    "newtab_live_wallpaper": "Renders a smooth procedural Canvas animated background on the New Tab page.",
    "newtab_dashboard_widgets": "Displays World Clock, Quick Notes, Mini Calculator, and live Tab/RAM stats on the New Tab page.",
    "memory_saver_mode": "Controls how aggressively background tabs are put to sleep (Moderate, Balanced, or Maximum).",
    "efficiency_mode": "Balances CPU/timer throttling and tab sleeping to save battery life.",
    "cpu_limiter_pct": "Soft CPU budget target for the browser and Resource Control monitor (0 = unlimited).",
    "ram_limiter_mb": "Soft RAM budget in MB; triggers tab sleeping when exceeded (0 = unlimited).",
    "net_limiter_kbps": "Simulated network bandwidth cap in KB/s for page fetches and DevTools testing (0 = unlimited).",
    "kids_mode_enabled": "Enables child-safe browsing with strict SafeSearch and PIN-protected exit.",
})
CHOICES.update({
    "security_level": [["standard", "Standard (full web compatibility)"], ["safer", "Safer (block WebGL, WebRTC, remote fonts)"], ["safest", "Safest (maximum anti-fingerprinting & script hardening)"]],
    "tracking_prevention_preset": [["basic", "Basic"], ["balanced", "Balanced (recommended)"], ["strict", "Strict"]],
    "web_shader_preset": [["none", "Off"], ["bluelight", "Blue-light eye comfort"], ["rgx_sharpen", "RGX HD clarity & contrast"], ["high_contrast", "High-contrast boost"], ["cinema", "Cinema vignette"], ["crt", "Retro CRT scanlines"]],
    "newtab_live_wallpaper": [["none", "Off"], ["aurora", "Aurora borealis"], ["starfield", "Deep space starfield"], ["cybergrid", "Neon cyber grid"], ["matrix", "Matrix rain"], ["waves", "Calm ocean waves"]],
    "memory_saver_mode": [["moderate", "Moderate (sleep after 4h)"], ["balanced", "Balanced (sleep after 1h)"], ["maximum", "Maximum (sleep after 10m)"]],
    "efficiency_mode": [["off", "Off"], ["balanced", "Balanced"], ["maximum", "Maximum battery savings"]],
})
RANGE.update({
    "auto_archive_tabs_hours": [0, 720],
    "ui_sound_volume": [0, 100],
    "cpu_limiter_pct": [0, 100],
    "ram_limiter_mb": [0, 32768],
    "net_limiter_kbps": [0, 100000],
})
