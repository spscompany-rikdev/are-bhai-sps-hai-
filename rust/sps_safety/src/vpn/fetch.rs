//! Downloads the free helper programs once, from their official releases (parity with `sps_vpn_fetch.py`).
//! Download = `curl` (Windows 10+, macOS and most Linux have it; PowerShell / wget as fallbacks). Unpacking = the system `tar`.
//! The Tor bundle is checked against the SHA-256 list published next to it; a mismatch is never installed.
use super::helper::{exe_name, no_window};
use sha2::{Digest, Sha256};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

const REPOS: [&str; 2] = ["windtf/wireproxy", "pufferffish/wireproxy"];
const ALLOWED_PREFIXES: [&str; 5] = [
    "https://github.com/",
    "https://api.github.com/",
    "https://aus1.torproject.org/",
    "https://dist.torproject.org/",
    "https://download.wireguard.com/",
];

pub fn sha256_hex(data: &[u8]) -> String {
    let mut h = Sha256::new();
    h.update(data);
    let out = h.finalize();
    let mut s = String::with_capacity(64);
    for b in out.iter() {
        s.push_str(&format!("{:02x}", b));
    }
    s
}

/// ("windows" | "linux" | "darwin", "amd64" | "arm64" | "386") of this program; None on other systems.
pub fn platform_tag() -> Option<(&'static str, &'static str)> {
    let os = if cfg!(target_os = "windows") { "windows" } else if cfg!(target_os = "linux") { "linux" } else if cfg!(target_os = "macos") { "darwin" } else { return None };
    let arch = if cfg!(target_arch = "aarch64") { "arm64" } else if cfg!(target_arch = "x86") { "386" } else { "amd64" };
    Some((os, arch))
}

/// Archive names to try, in order (Windows on ARM can run the x64 build).
pub fn wireproxy_names(os: &str, arch: &str) -> Vec<String> {
    let mut archs = vec![arch.to_string()];
    if os == "windows" && arch == "arm64" {
        archs.push("amd64".to_string());
    }
    let mut names = Vec::new();
    for a in archs {
        names.push(format!("wireproxy_{}_{}.tar.gz", os, a));
        names.push(format!("wireproxy_{}_{}.zip", os, a));
    }
    names
}

/// Only these hosts are ever contacted, and only over https; no quotes or spaces (the address is also used in a PowerShell command).
pub fn allowed_url(url: &str) -> bool {
    ALLOWED_PREFIXES.iter().any(|p| url.starts_with(p)) && url.len() <= 600 && url.bytes().all(|c| c > b' ' && c < 0x7f && c != b'\'' && c != b'"' && c != b'`' && c != b'$')
}

/// Archive member names must stay inside the target folder.
pub fn safe_member(name: &str) -> bool {
    if name.is_empty() || name.starts_with('/') || name.starts_with('\\') || name.contains('\0') || name.contains(':') {
        return false;
    }
    !name.split(['/', '\\']).any(|part| part == "..")
}

fn read_json_string(b: &[u8], start: usize) -> Option<(String, usize)> {
    if b.get(start) != Some(&b'"') {
        return None;
    }
    let mut out: Vec<u8> = Vec::new();
    let mut i = start + 1;
    while i < b.len() {
        match b[i] {
            b'"' => return Some((String::from_utf8_lossy(&out).into_owned(), i + 1)),
            b'\\' => {
                let n = *b.get(i + 1)?;
                out.push(if n == b'"' || n == b'\\' || n == b'/' { n } else { b'?' });
                i += 2;
            }
            c => {
                out.push(c);
                i += 1;
            }
        }
    }
    None
}

/// The string value of a key at the TOP level of a JSON object (nested keys with the same name are ignored).
pub fn top_level_string(json: &str, key: &str) -> Option<String> {
    let b = json.as_bytes();
    let mut i = 0;
    let mut depth = 0i32;
    while i < b.len() {
        match b[i] {
            b'{' | b'[' => {
                depth += 1;
                i += 1;
            }
            b'}' | b']' => {
                depth -= 1;
                i += 1;
            }
            b'"' => {
                let (s, next) = read_json_string(b, i)?;
                i = next;
                if depth == 1 {
                    let mut j = i;
                    while j < b.len() && b[j].is_ascii_whitespace() {
                        j += 1;
                    }
                    if j < b.len() && b[j] == b':' && s == key {
                        j += 1;
                        while j < b.len() && b[j].is_ascii_whitespace() {
                            j += 1;
                        }
                        return read_json_string(b, j).map(|(v, _)| v);
                    }
                }
            }
            _ => i += 1,
        }
    }
    None
}

/// From the GitHub "latest release" answer: the download address of the wireproxy archive for this system.
pub fn find_asset_url(json: &str, os: &str, arch: &str) -> Option<String> {
    let key = "\"browser_download_url\"";
    let wanted = format!("/wireproxy_{}_{}", os, arch);
    let mut rest = json;
    while let Some(p) = rest.find(key) {
        rest = &rest[p + key.len()..];
        let q1 = rest.find('"')?;
        let tail = &rest[q1 + 1..];
        let q2 = tail.find('"')?;
        let url = &tail[..q2];
        if url.contains(&wanted) && (url.ends_with(".tar.gz") || url.ends_with(".zip")) && allowed_url(url) {
            return Some(url.to_string());
        }
        rest = &tail[q2..];
    }
    None
}

pub fn tor_asset_name(tor_os: &str, tor_arch: &str, version: &str) -> String {
    format!("tor-expert-bundle-{}-{}-{}.tar.gz", tor_os, tor_arch, version)
}

pub fn valid_tor_version(v: &str) -> bool {
    !v.is_empty() && v.len() <= 20 && v.bytes().all(|c| c.is_ascii_digit() || c == b'.') && !v.starts_with('.') && !v.ends_with('.')
}

/// The published SHA-256 of `name` from a `sha256sums` list ("<hash>  <name>").
pub fn parse_sums(text: &str, name: &str) -> Option<String> {
    for line in text.lines() {
        let mut it = line.split_whitespace();
        let hash = match it.next() {
            Some(h) => h,
            None => continue,
        };
        let file = it.last().unwrap_or("").trim_start_matches('*');
        if file == name && hash.len() == 64 && hash.bytes().all(|c| c.is_ascii_hexdigit()) {
            return Some(hash.to_lowercase());
        }
    }
    None
}

fn run_ok(cmd: &str, args: &[&str]) -> bool {
    let mut c = Command::new(cmd);
    c.args(args).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null());
    no_window(&mut c);
    matches!(c.status(), Ok(s) if s.success())
}

fn run_output(cmd: &str, args: &[&str]) -> Result<Vec<u8>, String> {
    let mut c = Command::new(cmd);
    c.args(args).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::null());
    no_window(&mut c);
    match c.output() {
        Ok(o) if o.status.success() => Ok(o.stdout),
        Ok(_) => Err(format!("{} failed", cmd)),
        Err(e) => Err(format!("{} is not available: {}", cmd, e)),
    }
}

/// Downloads `url` into the file `dest`.
pub fn download(url: &str, dest: &Path) -> Result<(), String> {
    if !allowed_url(url) {
        return Err("this download address is not allowed".to_string());
    }
    let d = dest.to_string_lossy().into_owned();
    let _ = fs::remove_file(dest);
    if run_ok("curl", &["-fsSL", "--retry", "2", "--connect-timeout", "20", "--max-time", "300", "-A", "SPS-Browser-helper-download", "-o", &d, url]) && dest.is_file() {
        return Ok(());
    }
    let _ = fs::remove_file(dest);
    #[cfg(windows)]
    {
        let script = format!("$ProgressPreference='SilentlyContinue';Invoke-WebRequest -UseBasicParsing -Uri '{}' -OutFile '{}'", url, d.replace('\'', "''"));
        if run_ok("powershell", &["-NoProfile", "-NonInteractive", "-Command", &script]) && dest.is_file() {
            return Ok(());
        }
    }
    #[cfg(not(windows))]
    {
        if run_ok("wget", &["-q", "-O", &d, url]) && dest.is_file() {
            return Ok(());
        }
    }
    let _ = fs::remove_file(dest);
    Err(format!("download failed ({})", url.split('?').next().unwrap_or("")))
}

fn list_archive(archive: &Path) -> Result<Vec<String>, String> {
    let out = run_output("tar", &["-tf", &archive.to_string_lossy()])?;
    Ok(String::from_utf8_lossy(&out).lines().map(|l| l.trim_end_matches('\r').to_string()).filter(|l| !l.is_empty()).collect())
}

fn basename(p: &str) -> &str {
    p.rsplit(['/', '\\']).next().unwrap_or(p)
}

fn make_executable(p: &Path) {
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let _ = fs::set_permissions(p, fs::Permissions::from_mode(0o755));
    }
    #[cfg(not(unix))]
    {
        let _ = p;
    }
}

fn unpack_member(archive: &Path, exe: &str, dest_dir: &Path) -> Result<PathBuf, String> {
    let members = list_archive(archive)?;
    let m = members.iter().find(|m| safe_member(m) && basename(m) == exe).ok_or_else(|| format!("{} is not in the archive", exe))?;
    let bytes = run_output("tar", &["-xOf", &archive.to_string_lossy(), m])?;
    if bytes.len() < 1024 {
        return Err("the unpacked program is too small to be real".to_string());
    }
    let path = dest_dir.join(exe);
    let tmp = dest_dir.join(format!("{}.part", exe));
    fs::write(&tmp, &bytes).map_err(|e| format!("cannot save the program: {}", e))?;
    make_executable(&tmp);
    fs::rename(&tmp, &path).map_err(|e| format!("cannot save the program: {}", e))?;
    Ok(path)
}

fn fetch_member(url: &str, exe: &str, dest_dir: &Path) -> Result<PathBuf, String> {
    let file = dest_dir.join(".download.part");
    download(url, &file)?;
    let r = unpack_member(&file, exe, dest_dir);
    let _ = fs::remove_file(&file);
    r
}

/// Puts wireproxy(.exe) into `dest_dir` and returns its path. The plain download links come first (no API limits).
pub fn fetch_wireproxy(dest_dir: &Path) -> Result<PathBuf, String> {
    let (os, arch) = platform_tag().ok_or_else(|| "this system is not supported".to_string())?;
    fs::create_dir_all(dest_dir).map_err(|e| format!("cannot use the folder: {}", e))?;
    let exe = exe_name("wireproxy");
    let mut errors: Vec<String> = Vec::new();
    for repo in REPOS.iter() {
        for n in wireproxy_names(os, arch) {
            match fetch_member(&format!("https://github.com/{}/releases/latest/download/{}", repo, n), &exe, dest_dir) {
                Ok(p) => return Ok(p),
                Err(e) => errors.push(e),
            }
        }
    }
    for repo in REPOS.iter() {
        let api = dest_dir.join(".release.json");
        if download(&format!("https://api.github.com/repos/{}/releases/latest", repo), &api).is_ok() {
            let text = fs::read_to_string(&api).unwrap_or_default();
            let _ = fs::remove_file(&api);
            let mut archs = vec![arch];
            if os == "windows" && arch == "arm64" {
                archs.push("amd64");
            }
            for a in archs {
                if let Some(u) = find_asset_url(&text, os, a) {
                    match fetch_member(&u, &exe, dest_dir) {
                        Ok(p) => return Ok(p),
                        Err(e) => errors.push(e),
                    }
                }
            }
        }
    }
    let last: Vec<String> = errors.iter().rev().take(3).cloned().collect();
    Err(format!("wireproxy could not be downloaded: {}", last.join(" | ")))
}

fn remove_symlinks(dir: &Path) {
    if let Ok(rd) = fs::read_dir(dir) {
        for e in rd.flatten() {
            let p = e.path();
            if let Ok(m) = fs::symlink_metadata(&p) {
                if m.file_type().is_symlink() {
                    let _ = fs::remove_file(&p);
                } else if m.is_dir() {
                    remove_symlinks(&p);
                }
            }
        }
    }
}

/// Installs the Tor expert bundle into `<dest_dir>/tor` after checking its published SHA-256. Returns that folder.
pub fn fetch_tor(dest_dir: &Path) -> Result<PathBuf, String> {
    let (os, arch) = platform_tag().ok_or_else(|| "this system is not supported".to_string())?;
    let tor_os = match os { "windows" => "windows", "linux" => "linux", _ => "macos" };
    let tor_arch = match arch { "arm64" => "aarch64", "386" => "i686", _ => "x86_64" };
    fs::create_dir_all(dest_dir).map_err(|e| format!("cannot use the folder: {}", e))?;
    let info = dest_dir.join(".tor_info.json");
    download("https://aus1.torproject.org/torbrowser/update_3/release/downloads.json", &info)?;
    let text = fs::read_to_string(&info).unwrap_or_default();
    let _ = fs::remove_file(&info);
    let ver = top_level_string(&text, "version").ok_or_else(|| "could not read the Tor version".to_string())?;
    if !valid_tor_version(&ver) {
        return Err("unexpected Tor version string".to_string());
    }
    let base = format!("https://dist.torproject.org/torbrowser/{}/", ver);
    let mut archs = vec![tor_arch];
    if os == "windows" && tor_arch == "aarch64" {
        archs.push("x86_64"); // no ARM Windows build: x64 runs emulated
    }
    let file = dest_dir.join(".tor_bundle.part");
    let mut name = String::new();
    let mut last_err = "download failed".to_string();
    for ta in archs {
        let n = tor_asset_name(tor_os, ta, &ver);
        match download(&format!("{}{}", base, n), &file) {
            Ok(()) => {
                name = n;
                break;
            }
            Err(e) => last_err = e,
        }
    }
    if name.is_empty() {
        return Err(last_err);
    }
    let result = install_tor(&base, &name, &file, dest_dir);
    let _ = fs::remove_file(&file);
    result
}

fn install_tor(base: &str, name: &str, file: &Path, dest_dir: &Path) -> Result<PathBuf, String> {
    let sums_file = dest_dir.join(".tor_sums.part");
    download(&format!("{}sha256sums-signed-build.txt", base), &sums_file)?;
    let sums = fs::read_to_string(&sums_file).unwrap_or_default();
    let _ = fs::remove_file(&sums_file);
    let expect = parse_sums(&sums, name).ok_or_else(|| format!("no checksum published for {}", name))?;
    let data = fs::read(file).map_err(|e| format!("cannot read the download: {}", e))?;
    if sha256_hex(&data) != expect {
        return Err(format!("checksum of {} does not match - NOT installing it", name));
    }
    let members = list_archive(file)?;
    if let Some(bad) = members.iter().find(|m| !safe_member(m)) {
        return Err(format!("unsafe path in archive: {}", bad));
    }
    let dest = dest_dir.join("tor");
    let _ = fs::remove_dir_all(&dest);
    fs::create_dir_all(&dest).map_err(|e| format!("cannot use the folder: {}", e))?;
    if !run_ok("tar", &["-xf", &file.to_string_lossy(), "-C", &dest.to_string_lossy()]) {
        return Err("the Tor bundle could not be unpacked".to_string());
    }
    remove_symlinks(&dest);
    Ok(dest)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sha256_known_vectors() {
        assert_eq!(sha256_hex(b""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        assert_eq!(sha256_hex(b"abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }

    #[test]
    fn archive_names() {
        assert_eq!(wireproxy_names("linux", "amd64"), vec!["wireproxy_linux_amd64.tar.gz", "wireproxy_linux_amd64.zip"]);
        let w = wireproxy_names("windows", "arm64");
        assert_eq!(w.len(), 4);
        assert_eq!(w[2], "wireproxy_windows_amd64.tar.gz");
        assert_eq!(tor_asset_name("macos", "aarch64", "14.0.4"), "tor-expert-bundle-macos-aarch64-14.0.4.tar.gz");
        assert!(platform_tag().is_some());
    }

    #[test]
    fn only_official_hosts_over_https() {
        assert!(allowed_url("https://github.com/windtf/wireproxy/releases/latest/download/x.tar.gz"));
        assert!(allowed_url("https://dist.torproject.org/torbrowser/14.0.4/a.tar.gz"));
        assert!(allowed_url("https://aus1.torproject.org/torbrowser/update_3/release/downloads.json"));
        for bad in ["http://github.com/x", "https://github.com.evil.example/x", "https://evil.example/https://github.com/", "ftp://github.com/x", "", "https://github.com/x y",
                    "https://github.com/x'; calc; '", "https://github.com/x\"", "https://github.com/x`id`", "https://github.com/$(id)", "https://github.com/\u{e9}", "file:///etc/passwd"] {
            assert!(!allowed_url(bad), "{:?}", bad);
        }
        assert!(!allowed_url(&format!("https://github.com/{}", "a".repeat(700))));
    }

    #[test]
    fn archive_member_paths() {
        for ok in ["wireproxy", "dir/wireproxy.exe", "tor/tor/tor", "a/b/x/x/c", "a..b/c", "...hidden"] {
            assert!(safe_member(ok), "{}", ok);
        }
        for bad in ["", "/etc/passwd", "\\windows\\x", "../x", "a/../../x", "a\\..\\x", "C:/x", "a\0b", ".."] {
            assert!(!safe_member(bad), "{:?}", bad);
        }
    }

    #[test]
    fn top_level_json_strings() {
        let j = r#"{"downloads":{"version":"WRONG","linux":{"x":"y"}},"version" : "14.0.4","list":["version"],"note":"a \"version\": \"bad\""}"#;
        assert_eq!(top_level_string(j, "version").as_deref(), Some("14.0.4"));
        assert_eq!(top_level_string(j, "missing"), None);
        assert_eq!(top_level_string(r#"{"version":5}"#, "version"), None, "not a string");
        assert_eq!(top_level_string("", "version"), None);
        assert_eq!(top_level_string("{\"version\":\"unterminated", "version"), None);
        assert_eq!(top_level_string(r#"[{"version":"inner"}]"#, "version"), None, "arrays do not count as the top object");
    }

    #[test]
    fn tor_versions() {
        for ok in ["14.0.4", "15", "9.5.10"] {
            assert!(valid_tor_version(ok), "{}", ok);
        }
        for bad in ["", ".1", "1.", "1.2-rc", "1.2/../x", "v1", "1 2", &"1".repeat(30)] {
            assert!(!valid_tor_version(bad), "{:?}", bad);
        }
    }

    #[test]
    fn checksum_list() {
        let t = "aaaa  other-file.tar.gz\n".to_string() + &"AB".repeat(32) + "  tor-expert-bundle-linux-x86_64-14.0.4.tar.gz\n" + &"cd".repeat(32) + " *star.tar.gz\n";
        assert_eq!(parse_sums(&t, "tor-expert-bundle-linux-x86_64-14.0.4.tar.gz"), Some("ab".repeat(32)), "lower-cased");
        assert_eq!(parse_sums(&t, "star.tar.gz"), Some("cd".repeat(32)));
        assert_eq!(parse_sums(&t, "other-file.tar.gz"), None, "a short hash is not a checksum");
        assert_eq!(parse_sums(&t, "tor-expert-bundle-linux-x86_64-14.0.4"), None, "whole file names only");
        assert_eq!(parse_sums("", "x"), None);
    }

    #[test]
    fn release_list_asset_search() {
        let j = r#"{"assets":[{"name":"a","browser_download_url":"https://github.com/windtf/wireproxy/releases/download/v1/wireproxy_linux_arm64.tar.gz"},
                  {"name":"b","browser_download_url":"https://github.com/windtf/wireproxy/releases/download/v1/wireproxy_linux_amd64.tar.gz.sha256"},
                  {"name":"c","browser_download_url":"https://github.com/windtf/wireproxy/releases/download/v1/wireproxy_linux_amd64.tar.gz"},
                  {"name":"d","browser_download_url":"https://evil.example/wireproxy_linux_amd64.tar.gz"}]}"#;
        assert_eq!(find_asset_url(j, "linux", "amd64").as_deref(), Some("https://github.com/windtf/wireproxy/releases/download/v1/wireproxy_linux_amd64.tar.gz"));
        assert_eq!(find_asset_url(j, "linux", "arm64").as_deref(), Some("https://github.com/windtf/wireproxy/releases/download/v1/wireproxy_linux_arm64.tar.gz"));
        assert_eq!(find_asset_url(j, "windows", "amd64"), None);
        assert_eq!(find_asset_url("", "linux", "amd64"), None);
    }

    #[cfg(unix)]
    #[test]
    fn symlinks_are_removed_after_unpacking() {
        let d = std::env::temp_dir().join(format!("sps_vpn_fetch_test_{}", std::process::id()));
        let _ = fs::remove_dir_all(&d);
        fs::create_dir_all(d.join("sub")).unwrap();
        fs::write(d.join("sub").join("real"), b"x").unwrap();
        std::os::unix::fs::symlink("/etc/passwd", d.join("sub").join("link")).unwrap();
        std::os::unix::fs::symlink("/etc", d.join("toplink")).unwrap();
        remove_symlinks(&d);
        assert!(d.join("sub").join("real").is_file());
        assert!(fs::symlink_metadata(d.join("sub").join("link")).is_err());
        assert!(fs::symlink_metadata(d.join("toplink")).is_err());
        let _ = fs::remove_dir_all(&d);
    }

    #[test]
    fn downloads_refuse_foreign_addresses_without_touching_the_disk() {
        let p = std::env::temp_dir().join("sps_vpn_never_written.bin");
        let _ = fs::remove_file(&p);
        assert!(download("https://evil.example/x", &p).unwrap_err().contains("not allowed"));
        assert!(!p.exists());
    }
}
