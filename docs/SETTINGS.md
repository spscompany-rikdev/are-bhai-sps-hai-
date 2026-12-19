# Settings (527)

Status: **live** works at once · **restart** works after a restart · **guard** page protection injected at document start (next page load) · **ui** browser UI behaviour · **saved** stored, not enforced yet


## Security & privacy


### Page content

| Setting | Key | Default | Status |
|---|---|---|---|
| JavaScript | `javascript` | `true` | live |
| Plugins enabled | `plugins_enabled` | `true` | guard |
| Storage enabled | `storage_enabled` | `true` | live |
| Load images | `load_images` | `true` | live |
| JavaScript popups | `js_popups` | `false` | guard |
| Fullscreen | `fullscreen` | `true` | guard |
| Insecure content | `insecure_content` | `false` | guard |
| DNS prefetch | `dns_prefetch` | `true` | guard |
| Error pages | `error_pages` | `true` | live |
| Custom error pages | `custom_error_pages` | `true` | live |
| XSS auditing | `xss_auditing` | `true` | live |
| Local remote access | `local_remote_access` | `false` | live |
| Block data uri navigation | `block_data_uri_navigation` | `true` | guard |
| Block top level redirect | `block_top_level_redirect` | `false` | live |
| Block iframe sandbox escape | `block_iframe_sandbox_escape` | `true` | guard |
| Block prototype pollution | `block_prototype_pollution` | `false` | guard |
| Extension sandbox | `extension_sandbox` | `true` | live |
| Content security audit | `content_security_audit` | `true` | guard |

### Tracking protection

| Setting | Key | Default | Status |
|---|---|---|---|
| Security level (Tor-style presets) | `security_level` | `standard` | guard |
| Tracking prevention preset | `tracking_prevention_preset` | `balanced` | guard |
| Tracking protection | `tracking_protection` | `true` | live |
| Total cookie protection | `total_cookie_protection` | `true` | restart |
| Do not track | `do_not_track` | `true` | live |
| Block third-party cookies | `block_third_cookies` | `true` | live |
| Block third cookies incognito | `block_third_cookies_incognito` | `true` | live |
| Block social trackers | `block_social_trackers` | `true` | guard |
| Block cryptomining | `block_cryptomining` | `true` | guard |
| Block referrer header | `block_referrer_header` | `true` | live |
| Block ETag tracking | `block_etag_tracking` | `true` | live |
| Suppress tracking pixels | `suppress_tracking_pixels` | `true` | guard |
| Block topics API | `block_topics_api` | `true` | restart |
| Block attribution API | `block_attribution_api` | `true` | restart |
| Block fledge | `block_fledge` | `true` | restart |
| Block credential harvesting | `block_credential_harvesting` | `true` | live |
| Threat warnings | `threat_warnings` | `true` | live |
| Block known phishing / malware sites | `threat_protection` | `true` | live |
| Breach check | `breach_check` | `true` | live |

### Fingerprinting

| Setting | Key | Default | Status |
|---|---|---|---|
| Window letterboxing (anti-fingerprinting margins) | `window_letterboxing` | `false` | guard |
| Block fingerprinting | `block_fingerprinting` | `true` | guard |
| Block fingerprinting canvas | `block_fingerprinting_canvas` | `true` | guard |
| Block fingerprinting WebGL | `block_fingerprinting_webgl` | `true` | guard |
| Block fingerprinting audio | `block_fingerprinting_audio` | `true` | guard |
| Block fingerprinting fonts | `block_fingerprinting_fonts` | `true` | guard |
| Randomize canvas noise | `randomize_canvas_noise` | `true` | guard |
| Randomize WebGL vendor | `randomize_webgl_vendor` | `true` | guard |
| Spoof screen resolution | `spoof_screen_resolution` | `false` | guard |
| Spoof hardware concurrency | `spoof_hardware_concurrency` | `false` | guard |
| Spoof timezone | `spoof_timezone` | `false` | guard |
| Spoof language | `spoof_language` | `false` | guard |
| Block navigator plugins | `block_navigator_plugins` | `true` | guard |
| Block connection type | `block_connection_type` | `true` | guard |
| Block battery charging | `block_battery_charging` | `true` | guard |
| Block battery API | `block_battery_api` | `true` | guard |

### Connections and certificates

| Setting | Key | Default | Status |
|---|---|---|---|
| Upgrade to https | `https_only` | `true` | live |
| HTTPS upgrade strict | `https_upgrade_strict` | `true` | live |
| Hsts preload check | `hsts_preload_check` | `true` | live |
| Certificate errors | `certificate_errors` | `false` | live |
| Certificate transparency | `certificate_transparency` | `true` | live |
| Block mixed audio video | `block_mixed_audio_video` | `true` | live |
| CSP header injection | `csp_header_injection` | `false` | guard |
| Strict CSP injection | `strict_csp_injection` | `false` | guard |
| Secure DNS (DNS over HTTPS) | `secure_dns` | `false` | live |
| DNS over HTTPS URL | `dns_over_https_url` | `https://cloudflare-dns.com/dns-query` | live |
| Isolate origins | `isolate_origins` | `true` | restart |
| Block port scanning | `block_port_scanning` | `true` | restart |
| Block local network access | `block_local_network_access` | `true` | live |
| Sandbox untrusted sites | `sandbox_untrusted_sites` | `true` | live |

### Scams

| Setting | Key | Default | Status |
|---|---|---|---|
| Block fake virus and support-scam pages | `block_scareware` | `true` | guard |

### Device and web APIs

| Setting | Key | Default | Status |
|---|---|---|---|
| Block geolocation | `block_geolocation` | `false` | live |
| Block payment API | `block_payment_api` | `true` | guard |
| Block MIDI API | `block_midi_api` | `true` | guard |
| Block serial API | `block_serial_api` | `true` | guard |
| Block bluetooth API | `block_bluetooth_api` | `true` | guard |
| Block webusb | `block_webusb` | `true` | guard |
| Block webhid | `block_webhid` | `true` | guard |
| Block VR AR API | `block_vr_ar_api` | `true` | guard |
| Block idle detection | `block_idle_detection` | `true` | guard |
| Block screen capture | `block_screen_capture` | `false` | live |
| Block shared worker | `block_shared_worker` | `false` | guard |
| Block broadcast channel | `block_broadcast_channel` | `false` | guard |
| Block file system API | `block_file_system_api` | `false` | guard |
| Sanitize clipboard read | `sanitize_clipboard_read` | `true` | guard |
| Block ambient light sensor | `block_ambient_light_sensor` | `true` | guard |
| Block motion sensors | `block_motion_sensors` | `false` | guard |

### Permission prompts

| Setting | Key | Default | Status |
|---|---|---|---|
| Block popups | `block_popups` | `true` | live |
| Block notification prompts | `block_notification_prompts` | `false` | live |
| Block geolocation prompts | `block_geolocation_prompts` | `false` | live |
| Block camera prompts | `block_camera_prompts` | `false` | live |
| Block mic prompts | `block_mic_prompts` | `false` | live |
| Block autoplay video | `block_autoplay_video` | `true` | restart |
| Block autoplay audio | `block_autoplay_audio` | `true` | restart |
| Web notifications | `web_notifications` | `true` | live |
| Quiet notification UI | `quiet_notification_ui` | `false` | live |
| Popup exceptions | `popup_exceptions` | `{}` | ui |

### Cleaning up

| Setting | Key | Default | Status |
|---|---|---|---|
| Clear on exit | `clear_on_exit` | `false` | live |
| Forgetful browsing (auto-clear site data when last tab closes) | `forgetful_browsing` | `false` | ui |
| Require PIN lock to open Private tabs | `private_pin_lock` | `false` | saved |
| Kids Mode (PIN-locked SafeSearch & child-safe filter) | `kids_mode_enabled` | `false` | saved |
| Profile isolation strict | `profile_isolation_strict` | `true` | ui |
| Force safe search | `force_safe_search` | `false` | live |
| Safe player on | `safe_player_on` | `false` | live |
| Safe player pin | `safe_player_pin` | `""` | live |

## Emergency lockdown (v29)


### Lockdown

| Setting | Key | Default | Status |
|---|---|---|---|
| LOCKDOWN MODE | `lockdown_mode` | `false` | live |
| Lockdown reason | `lockdown_reason` | `""` | live |
| Lockdown: allow only the whitelist | `lockdown_whitelist_only` | `false` | live |
| Lockdown whitelist (one site per line) | `lockdown_whitelist` | `""` | live |
| Lockdown disable JavaScript | `lockdown_disable_js` | `false` | live |
| Lockdown block all downloads | `lockdown_block_all_downloads` | `false` | live |

### Emergency switches

| Setting | Key | Default | Status |
|---|---|---|---|
| Emergency disable WebRTC | `emergency_disable_webrtc` | `false` | live |
| Emergency disable WebAssembly | `emergency_disable_wasm` | `false` | restart |
| Emergency force HTTPS | `emergency_force_https` | `false` | live |
| Emergency block list (one site per line) | `emergency_block_domains` | `""` | live |

## Ad and tracker blocking


### Blocker

| Setting | Key | Default | Status |
|---|---|---|---|
| Ad and tracker blocker | `adblock` | `true` | live |
| Adblock cosmetic | `adblock_cosmetic` | `true` | live |
| YouTube ad shield | `youtube_shield` | `true` | live |
| Filter auto update | `filter_auto_update` | `true` | live |
| Notify blocked | `notify_blocked` | `true` | live |
| Link preview | `link_preview` | `true` | guard |
| Preload hover links | `preload_hover_links` | `false` | guard |
| De-AMP and unwrap redirect tracking links | `de_amp_links` | `true` | guard |
| Offer Wayback Machine archive on 404 dead pages | `wayback_404_prompt` | `true` | guard |
| Offer clean distraction-free YouTube player | `duck_player_youtube` | `false` | guard |

## Downloads and download safety


### Downloads

| Setting | Key | Default | Status |
|---|---|---|---|
| Download path | `download_path` | `""` | live |
| Ask download location | `ask_download_location` | `false` | live |
| Max concurrent downloads | `max_concurrent_downloads` | `5` | live |
| Auto open download folder after save | `auto_open_download_folder_after_save` | `false` | live |
| Download progress in title | `download_progress_in_title` | `true` | live |
| Open PDF in browser | `open_pdf_in_browser` | `true` | live |
| Auto open types | `auto_open_types` | `[]` | live |

### Safe-download scan

| Setting | Key | Default | Status |
|---|---|---|---|
| Scan downloads before saving | `scan_downloads` | `true` | live |
| Fast download scanning | `fast_download_scanning` | `true` | live |
| Scan archives before saving | `scan_archives_before_saving` | `false` | live |
| Skip safe file deep scan | `skip_safe_file_deep_scan` | `true` | live |
| Max download scan MB | `max_download_scan_mb` | `150` | live |
| Download scan sample KB | `download_scan_sample_kb` | `512` | live |
| Ask before large downloads | `ask_before_large_downloads` | `false` | live |
| Large download warning MB | `large_download_warning_mb` | `500` | live |
| Trusted download sites (one per line) | `trusted_download_domains` | `""` | live |
| Allow trusted download domains | `allow_trusted_download_domains` | `true` | live |
| Keep download scan log | `keep_download_scan_log` | `true` | live |
| Block unknown executable sources | `block_unknown_executable_sources` | `false` | live |
| Warn executable downloads | `warn_executable_downloads` | `true` | live |
| Block double extension downloads | `block_double_extension_downloads` | `true` | live |
| Quarantine blocked downloads | `quarantine_blocked_downloads` | `true` | live |
| Block insecure downloads | `block_insecure_downloads` | `false` | live |

## General


### Search and start

| Setting | Key | Default | Status |
|---|---|---|---|
| Search engine | `search_engine` | `https://www.google.com/search?q=` | ui |
| Custom search engines | `custom_search_engines` | `{}` | live |
| Search shortcuts | `search_shortcuts` | `{}` | live |
| Instant answers | `instant_answers` | `true` | ui |
| Voice search | `voice_search` | `true` | ui |
| Address suggestions | `address_suggestions` | `true` | ui |
| Search suggestions | `search_suggestions` | `true` | live |
| Multi search | `multi_search` | `false` | live |
| Startup page | `startup_page` | `home` | live |
| Home page address | `homepage` | `""` | live |
| Show the profile picker at start | `profile_picker_on_start` | `true` | live |
| Restore tabs | `restore_tabs` | `true` | live |
| Restore last workspace | `restore_last_workspace` | `false` | live |
| Save last workspace | `save_last_workspace` | `true` | live |
| Run on startup | `run_on_startup` | `false` | live |
| Background mode | `background_mode` | `false` | restart |
| Always on top | `always_on_top` | `false` | live |

### Language and region

| Setting | Key | Default | Status |
|---|---|---|---|
| Preferred languages of web pages | `language` | `en` | live |
| Timezone | `timezone` | `auto` | guard |
| Spell check | `spell_check` | `true` | live |
| Auto translate offer | `auto_translate_offer` | `true` | live |
| User agent | `user_agent` | `Default` | live |

### Forms and passwords

| Setting | Key | Default | Status |
|---|---|---|---|
| Save passwords | `save_passwords` | `true` | live |
| Autofill | `autofill` | `true` | live |
| Address autofill enabled | `address_autofill_enabled` | `true` | live |
| Form autofill | `form_autofill` | `true` | live |
| Save form data | `save_form_data` | `true` | live |
| Auto signin | `auto_signin` | `false` | live |
| Website password gen | `website_password_gen` | `true` | live |

## Animations (every transition)


### Transitions

| Setting | Key | Default | Status |
|---|---|---|---|
| Animation style | `animation_style` | `smooth` | ui |
| Animation speed | `animation_speed` | `1.0` | ui |
| Tab open animation | `tab_open_animation` | `true` | ui |
| Tab close animation | `tab_close_animation` | `true` | ui |
| Panel slide animation | `panel_slide_animation` | `true` | ui |
| Page transition animation | `page_transition_animation` | `true` | ui |
| Ripple effect | `ripple_effect` | `true` | ui |
| Icon style | `icon_style` | `outline` | ui |
| UI density | `ui_density` | `normal` | ui |
| Window corner radius | `window_corner_radius` | `10` | ui |

## Appearance and animations


### Theme

| Setting | Key | Default | Status |
|---|---|---|---|
| Dark mode | `dark_mode` | `false` | ui |
| Follow system dark mode | `follow_system_dark_mode` | `true` | ui |
| Theme | `theme` | `SPS Light` | ui |
| Accent color | `accent_color` | `#1a73e8` | ui |
| Custom theme | `custom_theme` | `{}` | live |
| Real-time page shader filter | `web_shader_preset` | `none` | guard |
| Compact mode | `compact_mode` | `false` | ui |
| Font size | `font_size` | `16` | ui |
| Default font size | `default_font_size` | `0` | live |
| Min font size | `min_font_size` | `0` | live |
| Standard font | `standard_font` | `""` | live |
| Serif font | `serif_font` | `""` | live |
| Sans serif font | `sans_serif_font` | `""` | live |
| Fixed font | `fixed_font` | `""` | live |
| Zoom factor | `zoom_factor` | `1.0` | live |
| Page zoom step | `page_zoom_step` | `10` | live |
| Per site zoom | `per_site_zoom` | `{}` | live |

### Animations

| Setting | Key | Default | Status |
|---|---|---|---|
| Animations | `animations` | `true` | ui |
| Reduce motion | `reduce_motion` | `false` | guard |
| Browser UI sound effects | `ui_sound_effects` | `false` | ui |
| UI sound volume (%) | `ui_sound_volume` | `40` | ui |
| Dropdown windows | `dropdown_windows` | `true` | ui |
| Smooth scroll | `smooth_scroll` | `true` | guard |
| Smooth tab switch | `smooth_tab_switch` | `true` | ui |
| Flag reduce UI animations | `flags_reduce_ui_animations` | `false` | restart |
| Flag smooth scrolling | `flags_smooth_scrolling` | `true` | restart |

### Window

| Setting | Key | Default | Status |
|---|---|---|---|
| Custom titlebar | `custom_titlebar` | `true` | restart |
| Pages in dropdown | `pages_in_dropdown` | `true` | live |
| Vertical tabs | `vertical_tabs` | `false` | live |
| Tab position | `tab_position` | `top` | live |
| Show Web Panels sidebar (Messengers, Music, Custom sites) | `web_panels_enabled` | `true` | saved |
| Sidebar visible | `sidebar_visible` | `true` | live |
| Sidebar width | `sidebar_width` | `230` | live |
| Sidebar bookmarks tree | `sidebar_bookmarks_tree` | `true` | live |
| Show bookmarks bar | `show_bookmarks_bar` | `true` | live |
| Show status bar | `show_status_bar` | `true` | live |
| Show tab count | `show_tab_count` | `true` | live |
| Immersive fullscreen | `immersive_fullscreen` | `true` | live |
| Toolbar customizable | `toolbar_customizable` | `true` | live |
| Extensions toolbar visible | `extensions_toolbar_visible` | `true` | live |
| Extension toolbar overflow | `ext_toolbar_overflow` | `true` | live |
| Focus mode | `focus_mode` | `false` | live |
| Split view enabled | `split_view_enabled` | `false` | live |
| Touch mode | `touch_mode` | `false` | live |

## Tabs and navigation


### Tabs

| Setting | Key | Default | Status |
|---|---|---|---|
| Enable Workspaces switcher | `workspaces_enabled` | `true` | saved |
| Two-level tab stacks for active tab groups | `two_level_tab_stacks` | `true` | saved |
| Peek link preview modal (Alt + Click) | `tab_peek_enabled` | `true` | saved |
| Auto-archive inactive tabs (hours, 0 = off) | `auto_archive_tabs_hours` | `0` | ui |
| Enable tab groups | `enable_tab_groups` | `true` | live |
| Tab grouping auto | `tab_grouping_auto` | `false` | live |
| Letter icon for pages without an icon | `tab_emoji_favicon` | `true` | live |
| Tab tooltip full URL | `tab_tooltip_full_url` | `true` | ui |
| Tab preview hover | `tab_preview_hover` | `true` | live |
| Double click tab close | `double_click_tab_close` | `false` | ui |
| Middle click new tab | `middle_click_new_tab` | `true` | guard |
| Scroll tabs with wheel | `scroll_tabs_with_wheel` | `true` | ui |
| Tab audio indicator | `tab_audio_indicator` | `true` | live |
| Tab audio waveform | `tab_audio_waveform` | `true` | live |
| Color per tab | `color_per_tab` | `false` | live |
| Open links in background | `open_links_in_background` | `false` | live |
| Open bookmarks in background | `open_bookmarks_in_background` | `false` | live |
| Confirm before close | `confirm_before_close` | `true` | live |
| Confirm on form close | `confirm_on_form_close` | `true` | live |
| Confirm bulk tab actions | `confirm_bulk_tab_actions` | `true` | live |
| Close duplicate keep active | `close_duplicate_keep_active` | `true` | live |
| Bulk reload skips about pages | `bulk_reload_skips_about_pages` | `true` | live |
| Tab sort ignores prefix icons | `tab_sort_ignores_prefix_icons` | `true` | live |
| Copy tabs include incognito | `copy_tabs_include_incognito` | `false` | live |
| Clipboard multi URL open limit | `clipboard_multi_url_open_limit` | `30` | live |
| Markdown export include titles | `markdown_export_include_titles` | `true` | live |
| Auto bookmark folder prefix | `auto_bookmark_folder_prefix` | `Session` | live |

### Navigation

| Setting | Key | Default | Status |
|---|---|---|---|
| Mouse gesture | `mouse_gesture` | `true` | guard |
| Overscroll navigation | `overscroll_navigation` | `true` | guard |
| Spatial navigation (Shift + Arrow keys between links) | `spatial_navigation` | `true` | guard |
| Panic button hotkey (instant mute + safe tab) | `panic_button_hotkey` | `F9` | ui |
| URL bar show etld | `url_bar_show_etld` | `true` | live |
| Smart paste URL | `smart_paste_url` | `true` | live |
| Omnibox calculator | `omnibox_calculator` | `true` | live |
| Unit converter | `unit_converter` | `true` | live |
| Emoji picker | `emoji_picker` | `true` | live |
| Scroll to top btn | `scroll_to_top_btn` | `true` | guard |
| Custom shortcuts | `custom_shortcuts` | `{}` | saved |
| Shortcuts cheatsheet | `shortcuts_cheatsheet` | `true` | live |
| Default QR service | `default_qr_service` | `https://api.qrserver.com/v1/create-qr-code/?size=320x320&data=` | ui |

## New-tab page


### Layout

| Setting | Key | Default | Status |
|---|---|---|---|
| New tab page | `new_tab_page` | `speed_dial` | live |
| New tab show search | `new_tab_show_search` | `true` | ui |
| New tab show shortcuts | `new_tab_show_shortcuts` | `true` | ui |
| Most visited sites as tiles | `newtab_most_visited` | `true` | live |
| Pinned sites | `newtab_pinned_sites` | `[]` | live |
| Hidden sites | `newtab_hidden_sites` | `[]` | live |
| Greeting | `newtab_show_greeting` | `true` | live |
| New tab show stats | `new_tab_show_stats` | `true` | ui |
| News under the search box | `newtab_show_news` | `true` | live |
| News region | `newtab_news_region` | `US:en` | live |
| News topic | `newtab_news_topic` | `top` | live |
| New tab show weather widget | `newtab_show_weather_widget` | `true` | live |
| New tab weather city | `newtab_weather_city` | `""` | live |

### Look

| Setting | Key | Default | Status |
|---|---|---|---|
| New tab wallpaper | `new_tab_wallpaper` | `""` | ui |
| New-tab animated live wallpaper | `newtab_live_wallpaper` | `none` | ui |
| Show modular dashboard widgets on New Tab | `newtab_dashboard_widgets` | `true` | ui |
| Soft clean background | `newtab_classic_white` | `true` | live |
| New tab nature bg | `newtab_nature_bg` | `true` | live |
| New tab nature style | `newtab_nature_style` | `forest` | live |
| Custom new tab HTML | `custom_new_tab_html` | `""` | live |

## Performance and stability


### Memory and energy

| Setting | Key | Default | Status |
|---|---|---|---|
| Tab sleep enabled | `tab_sleep_enabled` | `false` | live |
| Tab sleep minutes | `tab_sleep_minutes` | `15` | live |
| Tab memory limit | `tab_memory_limit` | `50` | live |
| Memory saver | `memory_saver` | `false` | live |
| Memory Saver intensity | `memory_saver_mode` | `balanced` | ui |
| Energy saver | `energy_saver` | `false` | live |
| Efficiency / Battery Saver profile | `efficiency_mode` | `balanced` | ui |
| CPU usage limiter (%, 0 = unlimited) | `cpu_limiter_pct` | `0` | ui |
| RAM usage soft limiter (MB, 0 = unlimited) | `ram_limiter_mb` | `0` | ui |
| Network throttling limiter (KB/s, 0 = unlimited) | `net_limiter_kbps` | `0` | ui |
| Hardware accel | `hardware_accel` | `true` | restart |
| Safe graphics mode (no GPU) | `safe_graphics` | `false` | restart |
| Game mode (sleep background tabs while a game runs) | `game_mode` | `true` | live |
| Play protected video (Netflix, Disney+) with the Widevine of Chrome or Edge | `widevine_auto` | `true` | restart |
| Wake lock | `wake_lock` | `false` | live |
| Performance monitor | `performance_monitor` | `false` | live |
| Task manager enabled | `task_manager_enabled` | `true` | live |

### Engine flags (restart needed)

| Setting | Key | Default | Status |
|---|---|---|---|
| Flag GPU rasterization | `flags_gpu_rasterization` | `true` | restart |
| Flag zero copy | `flags_zero_copy` | `false` | restart |
| Flag QUIC protocol | `flags_quic_protocol` | `true` | restart |
| Flag lazy image loading | `flags_lazy_image_loading` | `true` | restart |
| Flag back forward cache | `flags_back_forward_cache` | `true` | restart |
| Flag WebRTC h264 | `flags_webrtc_h264` | `true` | restart |
| Flag network quality estimator | `flags_network_quality_estimator` | `true` | restart |
| Flag force dark mode | `flags_force_dark_mode` | `false` | restart |
| Widevine CDM path | `widevine_cdm_path` | `""` | restart |

### Self-repair (v32)

| Setting | Key | Default | Status |
|---|---|---|---|
| Auto restart on hang | `auto_restart_on_hang` | `true` | live |
| Hang timeout seconds | `hang_timeout_seconds` | `45` | live |
| Auto restart on lag | `auto_restart_on_lag` | `true` | live |
| Auto recover crashed tabs | `auto_recover_crashed_tabs` | `true` | live |
| Tab restore on crash | `tab_restore_on_crash` | `true` | live |
| Memory watchdog | `memory_watchdog` | `true` | live |
| Memory watchdog limit MB | `memory_watchdog_limit_mb` | `0` | live |

### Sessions and history

| Setting | Key | Default | Status |
|---|---|---|---|
| Session auto save | `session_auto_save` | `true` | live |
| History retention days | `history_retention_days` | `30` | live |
| Local sync enabled | `local_sync_enabled` | `false` | live |
| Local sync interval min | `local_sync_interval_min` | `15` | live |
| Local sync what | `local_sync_what` | `bookmarks,passwords,history,settings` | ui |

## Page tools and reading


### Page appearance

| Setting | Key | Default | Status |
|---|---|---|---|
| Page dark filter | `page_dark_filter` | `false` | guard |
| Page text only mode | `page_text_only_mode` | `false` | guard |
| Auto dark mode sites | `auto_dark_mode_sites` | `false` | guard |
| Night shift enabled | `night_shift_enabled` | `false` | guard |
| Night shift intensity | `night_shift_intensity` | `50` | guard |
| Custom CSS | `custom_css` | `""` | guard |
| Custom CSS per site | `custom_css_per_site` | `true` | guard |
| Cookie banner autodismiss | `cookie_banner_autodismiss` | `false` | guard |
| Reading mode | `reading_mode` | `false` | guard |
| Reader mode auto | `reader_mode_auto` | `false` | guard |
| Reader mode font | `reader_mode_font` | `Georgia` | ui |
| Reading mode font size | `reading_mode_font_size` | `18` | ui |
| Reading mode width | `reading_mode_width` | `700` | ui |
| Speed reader enabled | `speed_reader_enabled` | `false` | guard |
| Speed reader WPM | `speed_reader_wpm` | `300` | guard |
| Word highlight | `word_highlight` | `true` | guard |

### Built-in viewers and tools

| Setting | Key | Default | Status |
|---|---|---|---|
| Screenshot tool v2 | `screenshot_tool_v2` | `true` | live |
| Screenshot format | `screenshot_format` | `png` | live |
| Screenshot include scrolled | `screenshot_include_scrolled` | `false` | live |
| Color picker tool | `color_picker_tool` | `true` | guard |
| JSON viewer | `json_viewer` | `true` | guard |
| CSV viewer | `csv_viewer` | `true` | guard |
| Markdown viewer | `markdown_viewer` | `true` | guard |
| Clipboard history enabled | `clipboard_history_enabled` | `true` | ui |
| Clipboard history max | `clipboard_history_max` | `20` | ui |
| Quick notes floating | `quick_notes_floating` | `false` | live |
| Enable picture-in-picture | `enable_pip` | `true` | live |
| Devtools theme | `devtools_theme` | `dark` | live |
| Devtools dock | `devtools_dock` | `bottom` | live |
| Profile display name | `profile_display_name` | `""` | ui |
| Work domains | `work_domains` | `[]` | live |
| Is work profile | `is_work_profile` | `false` | live |
| Pinned extensions | `pinned_extensions` | `[]` | live |
| Extension developer mode | `extension_dev_mode` | `false` | live |
| Update channel | `update_channel` | `Stable` | live |
| Check for updates | `check_for_updates` | `true` | live |
| Send usage stats | `send_usage_stats` | `false` | live |

## Accessibility


### Seeing and reading

| Setting | Key | Default | Status |
|---|---|---|---|
| High contrast | `high_contrast` | `false` | guard |
| Large cursor | `large_cursor` | `false` | guard |
| Dyslexia font | `dyslexia_font` | `false` | guard |
| Focus highlight | `focus_highlight` | `false` | guard |
| Caret browsing | `caret_browsing` | `false` | restart |
| Accessibility font scale | `accessibility_font_scale` | `1.0` | guard |
| Screen reader mode | `screen_reader_mode` | `false` | restart |
| Keyboard nav hints | `keyboard_nav_hints` | `false` | guard |
| Text to speech | `text_to_speech` | `true` | guard |
| Text to speech auto | `text_to_speech_auto` | `false` | guard |
| Text-to-speech rate | `tts_rate` | `1.0` | guard |

## Sandbox (high security)


### SPS Guard sandbox

| Setting | Key | Default | Status |
|---|---|---|---|
| Sandbox level | `sandbox_level` | `high` | live |
| Sandbox file monitor | `sandbox_file_monitor` | `true` | live |
| Sandbox ask new programs | `sandbox_ask_new_programs` | `true` | live |
| Sandbox scrub env | `sandbox_scrub_env` | `true` | live |
| Sandbox temp jail | `sandbox_temp_jail` | `true` | live |
| Sandbox job limits | `sandbox_job_limits` | `true` | live |
| Sandbox block child processes | `sandbox_block_child_processes` | `true` | live |
| Sandbox linux bwrap | `sandbox_linux_bwrap` | `true` | live |
| Sandbox net isolation | `sandbox_net_isolation` | `false` | live |

## VPN, proxy and AI


### Proxy

| Setting | Key | Default | Status |
|---|---|---|---|
| Proxy | `proxy_mode` | `system` | live |
| Proxy address (host:port or socks5://host:port) | `proxy_server` | `""` | live |

### SPS VPN (browser only or whole PC)

| Setting | Key | Default | Status |
|---|---|---|---|
| VPN mode | `vpn_mode` | `off` | live |
| Vpn kill switch | `vpn_kill_switch` | `true` | live |
| Vpn DNS leak protection | `vpn_dns_leak_protection` | `true` | live |
| Vpn auto connect | `vpn_auto_connect` | `false` | live |

### AI assistant and helper

| Setting | Key | Default | Status |
|---|---|---|---|
| Agent enabled | `agent_enabled` | `false` | live |
| AI URL | `ai_url` | `http://127.0.0.1:11434/v1` | live |
| AI model | `ai_model` | `llama3.2` | live |

## Sync and extensions


### Sync (encrypted folder)

| Setting | Key | Default | Status |
|---|---|---|---|
| Sync mode | `sync_mode` | `off` | live |
| Sync folder | `sync_folder` | `""` | live |
| Sync encrypt | `sync_encrypt` | `true` | live |
| Sync auto | `sync_auto` | `false` | live |

### Extensions

| Setting | Key | Default | Status |
|---|---|---|---|
| Extensions enabled | `extensions_enabled` | `true` | live |
| Allow Chrome Web Store installs | `extensions_allow_store` | `true` | live |
| Extensions allow unpacked | `extensions_allow_unpacked` | `false` | live |
| Update store extensions automatically | `extensions_auto_update` | `true` | live |

## Printing


### Default print settings

| Setting | Key | Default | Status |
|---|---|---|---|
| Print default paper | `print_default_paper` | `A4` | live |
| Print default margins | `print_default_margins` | `default` | live |
| Print scale | `print_scale` | `100` | live |
| Print landscape | `print_landscape` | `false` | live |
| Print background | `print_background` | `false` | live |
| Print headers | `print_headers` | `true` | live |

## Per-site settings


### Defaults for sites with no rule

| Setting | Key | Default | Status |
|---|---|---|---|
| Per site defaults JavaScript | `per_site_defaults_js` | `true` | live |
| Per site defaults images | `per_site_defaults_images` | `true` | live |

## Banking and safety watch


### Banking shield

| Setting | Key | Default | Status |
|---|---|---|---|
| Banking shield | `banking_shield` | `true` | live |
| No extensions on bank pages | `banking_block_extensions` | `true` | live |
| The AI may not read bank pages | `banking_block_ai_read` | `true` | live |
| My own bank sites (one per line) | `banking_extra_hosts` | `""` | live |

### Threat watch and updates

| Setting | Key | Default | Status |
|---|---|---|---|
| Daily watch for attacks on the web engine | `threat_watch` | `true` | live |
| Switch off risky features while an attack is active | `threat_auto_protect` | `true` | live |
| Install updates automatically | `auto_update_install` | `true` | live |

## Default browser


### System integration

| Setting | Key | Default | Status |
|---|---|---|---|
| Ask to make SPS Browser the default browser | `default_browser_check` | `true` | live |

## Other


### Other

| Setting | Key | Default | Status |
|---|---|---|---|
| Auto refresh enabled | `auto_refresh_enabled` | `false` | guard |
| Auto refresh interval | `auto_refresh_interval` | `60` | guard |
| Vpn conf | `vpn_conf` | `""` | live |

## Chrome Parity Suite (108 features)


### Tab Management

| Setting | Key | Default | Status |
|---|---|---|---|
| Tab hover card preview images | `chrome_tab_hover_cards_images` | `true` | ui |
| Show tab search button | `chrome_tab_search_button` | `true` | ui |
| Auto-collapse inactive tab groups | `chrome_tab_group_auto_collapse` | `false` | ui |
| Duplicate tab keeps group | `chrome_tab_duplicate_keep_group` | `true` | ui |
| Open new links beside active tab | `chrome_tab_new_adjacent` | `true` | ui |
| Switch to last active tab on close | `chrome_tab_switch_last_active` | `false` | ui |
| Tab close button position | `chrome_tab_close_btn_side` | `right` | ui |
| Keep pinned tabs awake | `chrome_tab_keep_pinned_awake` | `true` | ui |
| Show RAM usage on tab hover | `chrome_tab_memory_in_hover` | `true` | ui |
| Auto-scroll tab strip to active tab | `chrome_tab_scroll_to_active` | `true` | ui |
| Mute new tabs by default | `chrome_tab_mute_site_default` | `false` | ui |
| Drag tab to screen edge for split view | `chrome_tab_split_drag_edge` | `true` | ui |
| Show saved tab groups on bookmarks bar | `chrome_tab_group_save_bar` | `true` | ui |
| Show count badge on tab stacks | `chrome_tab_stack_badge` | `true` | ui |

### Omnibox & Search

| Setting | Key | Default | Status |
|---|---|---|---|
| Inline URL autocomplete | `chrome_omni_inline_autocomplete` | `true` | ui |
| Show lock / Not secure badge | `chrome_omni_show_https_badge` | `true` | ui |
| Show Copy Link icon in address bar | `chrome_omni_copy_link_btn` | `true` | ui |
| Context menu 'Search with default engine' | `chrome_omni_search_selected_menu` | `true` | ui |
| Highlight matching query in suggestions | `chrome_omni_highlight_query` | `true` | ui |
| Show site favicons in suggestions | `chrome_omni_show_favicons` | `true` | ui |
| Maximum omnibox suggestions | `chrome_omni_max_suggestions` | `8` | ui |
| Simplify URL when unfocused | `chrome_omni_trim_path_blur` | `false` | ui |
| Middle-click address bar to Paste & Go | `chrome_omni_middle_paste_go` | `true` | ui |
| Instant currency conversion in omnibox | `chrome_omni_currency_calc` | `true` | ui |
| Instant timezone conversion in omnibox | `chrome_omni_timezone_calc` | `true` | ui |
| Switch to open tab suggestion | `chrome_omni_tab_switch_match` | `true` | ui |

### Downloads & Files

| Setting | Key | Default | Status |
|---|---|---|---|
| Double-click download to open when complete | `chrome_dl_double_click_auto_open` | `true` | ui |
| Show downloads bubble on completion | `chrome_dl_bubble_on_complete` | `true` | ui |
| Play subtle sound when download completes | `chrome_dl_finish_sound` | `false` | ui |
| Keep download source URL metadata | `chrome_dl_preserve_referrer` | `true` | ui |
| Warn before closing with active downloads | `chrome_dl_warn_exit_active` | `true` | ui |
| Auto-rename duplicate filenames | `chrome_dl_auto_rename_dupes` | `true` | ui |
| Show live download speed | `chrome_dl_speed_mbps` | `true` | ui |
| Download PDFs instead of opening inline | `chrome_dl_pdf_external` | `false` | ui |
| Offer to resume interrupted downloads | `chrome_dl_resume_on_start` | `false` | ui |
| Show 'Show in folder' button | `chrome_dl_show_in_folder_btn` | `true` | ui |

### Privacy & Security

| Setting | Key | Default | Status |
|---|---|---|---|
| Run Safety Check on startup | `chrome_priv_safety_check_startup` | `true` | ui |
| Send Global Privacy Control (GPC) header | `chrome_priv_gpc_header` | `true` | ui |
| Third-party storage partitioning | `chrome_priv_partition_storage` | `true` | ui |
| Bounce tracking mitigation | `chrome_priv_block_bounce_trackers` | `true` | ui |
| HTTPS-First warning prompt | `chrome_priv_https_first_prompt` | `true` | ui |
| Auto-revoke unused site permissions | `chrome_priv_auto_revoke_perms` | `true` | ui |
| Block insecure mixed-content downloads | `chrome_priv_block_mixed_dl` | `true` | ui |
| Copy clean link (strip tracking params) | `chrome_priv_copy_clean_link` | `true` | ui |
| Block popups from sandboxed iframes | `chrome_priv_block_sandbox_popups` | `true` | ui |
| Prompt before local network access | `chrome_priv_local_net_prompt` | `true` | ui |
| Use quieter notification permission UI | `chrome_priv_quiet_notif_default` | `false` | ui |
| Clear site data when last tab closes | `chrome_priv_clear_site_on_close` | `false` | ui |
| Warn on reused or weak passwords | `chrome_priv_weak_pw_warning` | `true` | ui |
| Disable hyperlink auditing (ping) | `chrome_priv_disable_hyperlink_audit` | `true` | ui |

### Autofill & Passwords

| Setting | Key | Default | Status |
|---|---|---|---|
| Enable passkey / WebAuthn prompts | `chrome_af_passkey_support` | `true` | ui |
| Payment method autofill | `chrome_af_payment_methods` | `true` | ui |
| IBAN / bank field autofill | `chrome_af_iban_support` | `false` | ui |
| Require confirmation to export passwords | `chrome_af_pw_export_confirm` | `true` | ui |
| Password vault auto-lock (minutes) | `chrome_af_vault_autolock_min` | `15` | ui |
| Show reveal/hide password eye icon | `chrome_af_pw_reveal_toggle` | `true` | ui |
| One-time code (OTP) clipboard helper | `chrome_af_otp_helper` | `true` | ui |
| Show saved card nicknames | `chrome_af_card_nickname` | `true` | ui |
| Always prompt for CVC verification | `chrome_af_cvc_prompt` | `true` | ui |
| Autofill prediction hints | `chrome_af_field_tooltips` | `false` | ui |

### Appearance & Accessibility

| Setting | Key | Default | Status |
|---|---|---|---|
| Dock side panel on the right | `chrome_ui_side_panel_right` | `true` | ui |
| Show Home button on toolbar | `chrome_ui_show_home_btn` | `true` | ui |
| Show Reading Mode button in omnibox | `chrome_ui_reader_omnibox_btn` | `true` | ui |
| Dynamic system accent color | `chrome_ui_dynamic_accent` | `false` | ui |
| Modern thin overlay scrollbars | `chrome_ui_overlay_scrollbars` | `true` | ui |
| Always underline links | `chrome_ui_force_underline_links` | `false` | ui |
| Enable Live Caption bar | `chrome_ui_live_caption` | `false` | ui |
| Enhanced keyboard focus rings | `chrome_ui_focus_ring_boost` | `false` | ui |
| Show image alt-text tooltips | `chrome_ui_alt_text_tooltip` | `true` | ui |
| Auto-hide zoom indicator | `chrome_ui_zoom_autohide` | `true` | ui |
| Match scrollbars to dark mode | `chrome_ui_dark_scrollbars` | `true` | ui |
| Compact bookmarks bar spacing | `chrome_ui_compact_bm_bar` | `false` | ui |
| Smooth theme transition | `chrome_ui_smooth_theme_fade` | `true` | ui |
| Crisp HiDPI vector icons | `chrome_ui_high_dpi_icons` | `true` | ui |

### Media & PiP

| Setting | Key | Default | Status |
|---|---|---|---|
| Global media controls button | `chrome_media_global_controls` | `true` | ui |
| Auto Picture-in-Picture on tab switch | `chrome_media_auto_pip` | `true` | ui |
| Hardware-accelerated video decode | `chrome_media_hw_decode` | `true` | ui |
| Duck background tab audio | `chrome_media_audio_ducking` | `false` | ui |
| Remember volume per site | `chrome_media_remember_vol` | `true` | ui |
| Skip silent gaps in podcasts | `chrome_media_skip_silence` | `false` | ui |
| Audio equalizer preset | `chrome_media_eq_preset` | `flat` | ui |
| Hardware media key support | `chrome_media_lockscreen_keys` | `true` | ui |
| Hide local IP with WebRTC mDNS | `chrome_media_webrtc_mdns` | `true` | ui |
| Enable Cast / screen mirror option | `chrome_media_cast_prompt` | `true` | ui |

### Performance & Battery

| Setting | Key | Default | Status |
|---|---|---|---|
| Memory Saver aggressiveness | `chrome_perf_mem_saver_mode` | `balanced` | ui |
| Energy Saver battery threshold (%) | `chrome_perf_energy_threshold` | `20` | ui |
| Page preloading mode | `chrome_perf_preload_mode` | `standard` | ui |
| Lazy-load offscreen iframes | `chrome_perf_lazy_iframes` | `true` | ui |
| Throttle background tab timers | `chrome_perf_throttle_bg_timers` | `true` | ui |
| Persistent GPU shader cache | `chrome_perf_gpu_shader_cache` | `true` | ui |
| Auto-discard crashed background tabs | `chrome_perf_discard_crashed` | `true` | ui |
| Show mini FPS / RAM overlay | `chrome_perf_hud_overlay` | `false` | ui |
| Pause heavy background canvas loops | `chrome_perf_pause_bg_canvas` | `true` | ui |
| Adaptive slow-network hints | `chrome_perf_net_hint` | `true` | ui |
| Pre-warm new tab assets | `chrome_perf_startup_prewarm` | `true` | ui |
| Max renderer processes (0 = auto) | `chrome_perf_renderer_limit` | `0` | ui |

### Developer Tools

| Setting | Key | Default | Status |
|---|---|---|---|
| Open DevTools on new tabs | `chrome_dev_auto_open_newtab` | `false` | ui |
| Preserve network log across navigations | `chrome_dev_preserve_netlog` | `false` | ui |
| Disable cache while DevTools is open | `chrome_dev_disable_cache` | `false` | ui |
| Show pixel rulers on Inspect | `chrome_dev_show_rulers` | `false` | ui |
| Enable JS/CSS source maps | `chrome_dev_sourcemaps` | `true` | ui |
| Quick 'Copy CSS selector' helper | `chrome_dev_copy_selector` | `true` | ui |
| Built-in JSON pretty-print viewer | `chrome_dev_json_pretty` | `true` | ui |
| Sanitize cookies in HAR exports | `chrome_dev_har_sanitize` | `true` | ui |
| Show timestamps in Console | `chrome_dev_console_timestamps` | `false` | ui |
| Emulate prefers-color-scheme | `chrome_dev_emulate_scheme` | `auto` | ui |
| Toggle live page edit (designMode) | `chrome_dev_design_mode` | `false` | ui |
| Notify on uncaught JS page errors | `chrome_dev_auto_error_open` | `false` | ui |
