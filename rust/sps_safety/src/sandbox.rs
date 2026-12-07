//! SPS Guard sandbox - the OUTER sandbox around the browser (Chromium keeps its own renderer sandbox inside).
//! Port + upgrade of the Python `sandbox_policy.py`, `os_sandbox_windows.py`, `os_sandbox_linux.py`.
//!
//!   level_policy      what each level (standard / high / paranoid) switches on - one definition shared by C++ and the UI
//!   classify          is this file write worth asking the user about?  (a brand-new program/script outside the browser's own folders)
//!   scrub_env         environment variables that carry secrets (cloud keys, tokens ...) are removed before the browser starts
//!   bwrap_args        Linux: the bubblewrap command line (read-only system, private home and /tmp, only data+downloads writable)
//!   seccomp_bpf       Linux: a deny-list seccomp filter for bubblewrap (--seccomp FD): ptrace, kernel modules, kexec, perf ...
//!   macos_profile     macOS: a sandbox-exec profile that stops the browser writing outside its own folders and reading key stores
use crate::json::esc;
use std::path::Path;

// ───────────────────────────── levels ─────────────────────────────
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Policy {
    pub job_object: bool,          // Windows Job Object: kill-on-close + UI limits (no log-off, no desktop switch, no global hooks)
    pub scrub_env: bool,
    pub temp_jail: bool,           // TEMP/TMP -> private folder
    pub bwrap: bool,               // Linux bubblewrap / macOS sandbox-exec
    pub seccomp: u8,               // 0 none, 1 basic deny-list, 2 strict deny-list (adds ptrace, io_uring)
    pub file_monitor: bool,
    pub no_external_programs: bool,// never hand a file or link to another program
    pub proxy_only: bool,          // no direct connections: only via the proxy / VPN, DNS through the proxy
}
pub fn level_policy(level: &str) -> Policy {
    match level {
        "standard" => Policy { job_object: true, scrub_env: false, temp_jail: false, bwrap: false, seccomp: 0, file_monitor: true, no_external_programs: false, proxy_only: false },
        "paranoid" => Policy { job_object: true, scrub_env: true, temp_jail: true, bwrap: true, seccomp: 2, file_monitor: true, no_external_programs: true, proxy_only: false },
        _ => Policy { job_object: true, scrub_env: true, temp_jail: true, bwrap: true, seccomp: 1, file_monitor: true, no_external_programs: false, proxy_only: false },
    }
}
pub fn level_json(level: &str) -> String {
    let p = level_policy(level);
    format!("{{\"level\":{},\"jobObject\":{},\"scrubEnv\":{},\"tempJail\":{},\"bwrap\":{},\"seccomp\":{},\"fileMonitor\":{},\"noExternalPrograms\":{},\"proxyOnly\":{}}}",
        esc(level), p.job_object, p.scrub_env, p.temp_jail, p.bwrap, p.seccomp, p.file_monitor, p.no_external_programs, p.proxy_only)
}

// ───────────────────────────── file policy ─────────────────────────────
pub const DANGEROUS_EXT: [&str; 17] = [".exe", ".bat", ".cmd", ".ps1", ".vbs", ".wsf", ".hta", ".scr", ".reg", ".dll", ".msi", ".jar", ".sh", ".dmg", ".pkg", ".deb", ".rpm"];
pub const FRESH_SECONDS: u64 = 20;

fn norm(p: &str, windows: bool) -> String {
    let mut s = p.replace('\\', "/");
    while s.len() > 1 && s.ends_with('/') { s.pop(); }
    if windows { s = s.to_ascii_lowercase(); }
    s
}
fn under(path: &str, prefix: &str) -> bool { !prefix.is_empty() && (path == prefix || (path.starts_with(prefix) && path.as_bytes().get(prefix.len()) == Some(&b'/'))) }

pub struct Ctx<'a> { pub os: &'a str, pub browser_dir: &'a str, pub data_dir: &'a str, pub home: &'a str, pub extra_safe: &'a [String] }

/// Folders the browser needs for itself - never worth a question.
pub fn safe_prefixes(c: &Ctx) -> Vec<String> {
    let w = c.os == "windows";
    let mut v: Vec<String> = vec![c.browser_dir.into(), c.data_dir.into(), format!("{}/.sps_sandbox", c.home), format!("{}/.cache", c.home), format!("{}/.config", c.home)];
    v.extend(c.extra_safe.iter().cloned());
    if w {
        for var in ["APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "PROGRAMDATA", "SYSTEMROOT", "WINDIR", "PROGRAMFILES", "PROGRAMFILES(X86)"] { if let Ok(x) = std::env::var(var) { v.push(x); } }
        v.extend(["C:/Windows", "C:/Program Files", "C:/Program Files (x86)", "C:/ProgramData"].iter().map(|s| s.to_string()));
    } else {
        v.extend(["/proc", "/sys", "/dev", "/usr", "/lib", "/lib64", "/etc", "/tmp", "/var", "/opt", "/run", "/snap"].iter().map(|s| s.to_string()));
        if c.os == "macos" { v.extend(["/System", "/Library", "/private/var", "/Applications"].iter().map(|s| s.to_string())); }
    }
    v.into_iter().filter(|s| !s.is_empty()).map(|s| norm(&s, w)).collect()
}
/// -> Some("file_write") when the user must be asked.  Reading is never asked about.  `fresh` = created less than FRESH_SECONDS ago
/// (the C++ side looks at the file's creation time; a file that already existed is never "a new write").
pub fn classify(c: &Ctx, path: &str, write: Option<bool>, fresh: bool) -> Option<&'static str> {
    if path.is_empty() { return None; }
    let w = c.os == "windows";
    let p = norm(path, w);
    let ext = p.rfind('.').map(|i| p[i..].to_string()).unwrap_or_default();
    if safe_prefixes(c).iter().any(|s| under(&p, s)) { return None; }
    if DANGEROUS_EXT.contains(&ext.as_str()) && write != Some(false) && fresh { return Some("file_write"); }
    None
}

// ───────────────────────────── environment ─────────────────────────────
const SENSITIVE_PREFIX: &[&str] = &["AWS_", "AZURE_", "GCP_", "GOOGLE_APPLICATION_CREDENTIALS", "GITHUB_TOKEN", "GITLAB_", "NPM_TOKEN", "OPENAI_API_KEY", "ANTHROPIC_API_KEY",
    "DATABASE_URL", "DB_PASS", "SECRET_KEY", "PRIVATE_KEY", "API_KEY", "SSH_AUTH_SOCK", "SSH_AGENT_PID", "GPG_AGENT_INFO", "KUBECONFIG", "DOCKER_AUTH", "HF_TOKEN", "STRIPE_", "SLACK_TOKEN", "TWILIO_"];
const SENSITIVE_SUFFIX: &[&str] = &["_TOKEN", "_SECRET", "_PASSWORD", "_PASSWD", "_API_KEY", "_ACCESS_KEY", "_PRIVATE_KEY"];
pub fn is_sensitive_env(key: &str) -> bool {
    let k = key.to_ascii_uppercase();
    SENSITIVE_PREFIX.iter().any(|p| k.starts_with(p)) || SENSITIVE_SUFFIX.iter().any(|s| k.ends_with(s))
}
/// -> (kept, removed names)
pub fn scrub_env(vars: &[(String, String)]) -> (Vec<(String, String)>, Vec<String>) {
    let mut keep = Vec::new(); let mut gone = Vec::new();
    for (k, v) in vars { if is_sensitive_env(k) { gone.push(k.clone()) } else { keep.push((k.clone(), v.clone())) } }
    (keep, gone)
}
pub fn scrub_env_json(pairs: &str) -> String {   // input "K=V\nK2=V2"
    let vars: Vec<(String, String)> = pairs.lines().filter_map(|l| l.split_once('=')).map(|(k, v)| (k.to_string(), v.to_string())).collect();
    let (_, gone) = scrub_env(&vars);
    format!("[{}]", gone.iter().map(|k| esc(k)).collect::<Vec<_>>().join(","))
}

// ───────────────────────────── Linux: bubblewrap ─────────────────────────────
pub struct Bwrap<'a> {
    pub exe: &'a str, pub args: &'a [String], pub app_dir: &'a str, pub data_dir: &'a str, pub downloads_dir: &'a str, pub home: &'a str,
    pub sandbox_home: &'a str, pub sandbox_tmp: &'a str, pub uid: u32,
    pub display: &'a str, pub wayland: &'a str, pub xauthority: &'a str, pub xdg_runtime: &'a str, pub lang: &'a str,
    pub seccomp_fd: i32,   // -1 = none
    pub extra_ro: &'a [String],
}
pub fn bwrap_args(b: &Bwrap) -> Vec<String> {
    let mut c: Vec<String> = vec!["bwrap".into()];
    let mut add = |xs: &[&str]| for x in xs { c.push((*x).to_string()); };
    for d in ["/usr", "/lib", "/lib64", "/bin", "/sbin", "/etc"] { if Path::new(d).exists() { add(&["--ro-bind", d, d]); } }
    add(&["--proc", "/proc", "--dev", "/dev"]);
    add(&["--ro-bind-try", "/sys", "/sys", "--dev-bind-try", "/dev/dri", "/dev/dri", "--dev-bind-try", "/dev/nvidia0", "/dev/nvidia0", "--dev-bind-try", "/dev/nvidiactl", "/dev/nvidiactl"]);
    add(&["--bind", b.sandbox_tmp, "/tmp", "--ro-bind-try", "/tmp/.X11-unix", "/tmp/.X11-unix"]);
    add(&["--bind", b.sandbox_home, b.home]);
    add(&["--ro-bind", b.app_dir, b.app_dir]);
    add(&["--bind", b.data_dir, b.data_dir]);                       // the profile must survive
    if !b.downloads_dir.is_empty() { add(&["--bind-try", b.downloads_dir, b.downloads_dir]); }
    for d in b.extra_ro { add(&["--ro-bind-try", d, d]); }
    let run_user = format!("/run/user/{}", b.uid);
    let xdg = if b.xdg_runtime.is_empty() { run_user.as_str() } else { b.xdg_runtime };
    if Path::new(xdg).exists() { add(&["--bind", xdg, xdg]); }
    add(&["--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-cgroup-try", "--new-session", "--die-with-parent", "--clearenv"]);
    let env: [(&str, &str); 9] = [("PATH", "/usr/local/bin:/usr/bin:/bin"), ("HOME", b.home), ("DISPLAY", if b.display.is_empty() { ":0" } else { b.display }), ("XAUTHORITY", b.xauthority),
        ("WAYLAND_DISPLAY", b.wayland), ("XDG_RUNTIME_DIR", xdg), ("LANG", if b.lang.is_empty() { "en_US.UTF-8" } else { b.lang }), ("SPS_SANDBOX", "1"), ("TMPDIR", "/tmp")];
    for (k, v) in env { if !v.is_empty() { c.push("--setenv".into()); c.push(k.into()); c.push(v.into()); } }
    if b.seccomp_fd >= 0 { c.push("--seccomp".into()); c.push(b.seccomp_fd.to_string()); }
    c.push("--".into());
    c.push(b.exe.into());
    c.extend(b.args.iter().cloned());
    c
}

// ───────────────────────────── Linux: seccomp deny-list ─────────────────────────────
const AUDIT_ARCH_X86_64: u32 = 0xC000_003E;
const AUDIT_ARCH_AARCH64: u32 = 0xC000_00B7;
const RET_ALLOW: u32 = 0x7fff_0000;
const RET_EPERM: u32 = 0x0005_0001;
/// (name, x86_64, aarch64)
pub const DENY_BASIC: &[(&str, u32, u32)] = &[("process_vm_readv", 310, 270), ("process_vm_writev", 311, 271), ("kexec_load", 246, 104), ("kexec_file_load", 320, 294),
    ("init_module", 175, 105), ("finit_module", 313, 273), ("delete_module", 176, 106), ("perf_event_open", 298, 241), ("reboot", 169, 142),
    ("swapon", 167, 224), ("swapoff", 168, 225), ("acct", 163, 89), ("settimeofday", 164, 170)];
pub const DENY_STRICT_EXTRA: &[(&str, u32, u32)] = &[("ptrace", 101, 117), ("io_uring_setup", 425, 425), ("io_uring_enter", 426, 426), ("io_uring_register", 427, 427)];

fn bpf(code: u16, jt: u8, jf: u8, k: u32) -> [u8; 8] {
    let mut o = [0u8; 8];
    o[0..2].copy_from_slice(&code.to_le_bytes()); o[2] = jt; o[3] = jf; o[4..8].copy_from_slice(&k.to_le_bytes());
    o
}
/// level 1 = basic deny-list, 2 = strict.  arch "x86_64" | "aarch64".  Output = the raw `struct sock_filter[]` bubblewrap's --seccomp expects.
pub fn seccomp_bpf(level: u8, arch: &str) -> Vec<u8> {
    let x86 = arch == "x86_64";
    type Pick = fn(&(&str, u32, u32)) -> u32;
    let (audit, pick): (u32, Pick) = if x86 { (AUDIT_ARCH_X86_64, |e| e.1) } else { (AUDIT_ARCH_AARCH64, |e| e.2) };
    let mut nrs: Vec<u32> = DENY_BASIC.iter().map(pick).collect();
    if level >= 2 { nrs.extend(DENY_STRICT_EXTRA.iter().map(pick)); }
    // layout: 0 ld arch | 1 jeq arch | 2 ret deny | 3 ld nr | [x86: jset x32] | jeq per syscall | ret allow | ret deny
    let extra = if x86 { 1 } else { 0 };
    let total = 4 + extra + nrs.len() + 2;
    let deny_at = total - 1;
    let mut p: Vec<[u8; 8]> = vec![bpf(0x20, 0, 0, 4), bpf(0x15, 1, 0, audit), bpf(0x06, 0, 0, RET_EPERM), bpf(0x20, 0, 0, 0)];
    if x86 { let i = p.len(); p.push(bpf(0x45, (deny_at - i - 1) as u8, 0, 0x4000_0000)); }   // x32 ABI bit: deny
    for n in &nrs { let i = p.len(); p.push(bpf(0x15, (deny_at - i - 1) as u8, 0, *n)); }
    p.push(bpf(0x06, 0, 0, RET_ALLOW));
    p.push(bpf(0x06, 0, 0, RET_EPERM));
    debug_assert_eq!(p.len(), total);
    p.concat()
}

// ───────────────────────────── macOS ─────────────────────────────
fn sb_quote(s: &str) -> String { s.replace('\\', "\\\\").replace('"', "\\\"") }
pub fn macos_profile(home: &str, data_dir: &str, downloads_dir: &str) -> String {
    let mut s = String::from("(version 1)\n(allow default)\n");
    s += &format!("(deny file-write* (subpath \"{}\"))\n", sb_quote(home));
    for d in [data_dir, downloads_dir] { if !d.is_empty() { s += &format!("(allow file-write* (subpath \"{}\"))\n", sb_quote(d)); } }
    s += &format!("(allow file-write* (subpath \"{}/Library/Caches\") (subpath \"{}/Library/Preferences\") (subpath \"{}/Library/Saved Application State\") (subpath \"{}/Library/Logs\"))\n", sb_quote(home), sb_quote(home), sb_quote(home), sb_quote(home));
    for d in [".ssh", ".gnupg", ".aws", ".azure", ".kube", ".docker", "Library/Keychains", "Library/Application Support/Google", "Library/Application Support/Firefox", "Library/Cookies"] {
        s += &format!("(deny file-read* (subpath \"{}/{}\"))\n", sb_quote(home), d);
    }
    s
}

#[cfg(test)]
mod tests {
    use super::*;
    fn ctx<'a>(os: &'a str, extra: &'a [String]) -> Ctx<'a> { Ctx { os, browser_dir: "/opt/sps", data_dir: "/home/u/.local/share/sps", home: "/home/u", extra_safe: extra } }
    #[test]
    fn levels() {
        assert!(!level_policy("standard").bwrap && level_policy("high").bwrap && level_policy("paranoid").no_external_programs);
        assert_eq!(level_policy("nonsense"), level_policy("high"));
        assert!(level_json("high").contains("\"seccomp\":1"));
    }
    #[test]
    fn classify_asks_only_for_fresh_new_programs() {
        let c = ctx("linux", &[]);
        assert_eq!(classify(&c, "/home/u/Desktop/run.sh", Some(true), true), Some("file_write"));
        assert_eq!(classify(&c, "/home/u/Desktop/run.sh", Some(true), false), None, "an old file is never a new write");
        assert_eq!(classify(&c, "/home/u/Desktop/photo.png", Some(true), true), None);
        assert_eq!(classify(&c, "/home/u/Desktop/run.sh", Some(false), true), None, "reading is never asked");
        assert_eq!(classify(&c, "/opt/sps/helper.sh", None, true), None, "browser's own folder");
        assert_eq!(classify(&c, "/home/u/.local/share/sps/x.exe", None, true), None);
        assert_eq!(classify(&c, "/tmp/x.sh", None, true), None);
        assert_eq!(classify(&c, "", None, true), None);
    }
    #[test]
    fn windows_paths_are_case_insensitive() {
        let extra = vec!["D:\\Games".to_string()];
        let c = Ctx { os: "windows", browser_dir: "C:\\Program Files\\SPS Browser", data_dir: "C:\\Users\\u\\AppData\\Local\\SPS", home: "C:\\Users\\u", extra_safe: &extra };
        assert_eq!(classify(&c, "c:\\users\\U\\Desktop\\Setup.EXE", Some(true), true), Some("file_write"));
        assert_eq!(classify(&c, "C:\\PROGRAM FILES\\SPS BROWSER\\x.dll", Some(true), true), None);
        assert_eq!(classify(&c, "D:\\games\\a.exe", Some(true), true), None);
    }
    #[test]
    fn env_scrub() {
        let v: Vec<(String, String)> = [("PATH", "/bin"), ("AWS_SECRET_ACCESS_KEY", "x"), ("my_service_token", "y"), ("HOME", "/h"), ("SSH_AUTH_SOCK", "/s"), ("STRIPE_KEY", "k")].iter().map(|(a, b)| (a.to_string(), b.to_string())).collect();
        let (keep, gone) = scrub_env(&v);
        assert_eq!(keep.iter().map(|x| x.0.as_str()).collect::<Vec<_>>(), vec!["PATH", "HOME"]);
        assert_eq!(gone.len(), 4);
        assert_eq!(scrub_env_json("A=1\nGITHUB_TOKEN=x"), "[\"GITHUB_TOKEN\"]");
    }
    #[test]
    fn bwrap_command_shape() {
        let args = vec!["--no-first-run".to_string()];
        let b = Bwrap { exe: "/opt/sps/sps_browser", args: &args, app_dir: "/opt/sps", data_dir: "/home/u/.local/share/sps", downloads_dir: "/home/u/Downloads", home: "/home/u",
            sandbox_home: "/home/u/.sps_sandbox/home", sandbox_tmp: "/home/u/.sps_sandbox/tmp", uid: 1000, display: ":1", wayland: "", xauthority: "", xdg_runtime: "", lang: "", seccomp_fd: 9, extra_ro: &[] };
        let c = bwrap_args(&b);
        assert_eq!(c[0], "bwrap");
        let j = c.join(" ");
        assert!(j.contains("--clearenv") && j.contains("--die-with-parent") && j.contains("--unshare-pid") && j.contains("--seccomp 9"));
        assert!(j.contains("--bind /home/u/.sps_sandbox/home /home/u") && j.contains("--bind /home/u/.sps_sandbox/tmp /tmp"));
        assert!(!j.contains("--unshare-net"), "the browser needs the network");
        assert!(j.ends_with("-- /opt/sps/sps_browser --no-first-run"));
        let home_bind = c.windows(3).position(|w| w[0] == "--bind" && w[2] == "/home/u").unwrap();
        let data_bind = c.windows(3).position(|w| w[0] == "--bind" && w[2] == "/home/u/.local/share/sps").unwrap();
        assert!(home_bind < data_bind, "profile folder must be bound AFTER the private home so it stays visible");
        assert!(!j.contains("AWS_"));
    }
    #[test]
    fn seccomp_program_is_well_formed() {
        for (lvl, arch) in [(1u8, "x86_64"), (2, "x86_64"), (1, "aarch64"), (2, "aarch64")] {
            let p = seccomp_bpf(lvl, arch);
            assert_eq!(p.len() % 8, 0);
            let n = p.len() / 8;
            let ins = |i: usize| (u16::from_le_bytes([p[i * 8], p[i * 8 + 1]]), p[i * 8 + 2], p[i * 8 + 3], u32::from_le_bytes([p[i * 8 + 4], p[i * 8 + 5], p[i * 8 + 6], p[i * 8 + 7]]));
            assert_eq!(ins(0), (0x20, 0, 0, 4));
            assert_eq!(ins(n - 2).3, RET_ALLOW);
            assert_eq!(ins(n - 1).3, RET_EPERM);
            for i in 0..n { let (code, jt, jf, _) = ins(i); if code & 7 == 5 { assert!(i + 1 + jt as usize <= n - 1 && i + 1 + jf as usize <= n - 1, "jump out of range at {}", i); } }
            let nrs: Vec<u32> = (0..n).filter(|&i| ins(i).0 == 0x15).map(|i| ins(i).3).collect();
            let expect_ptrace = if arch == "x86_64" { 101 } else { 117 };
            assert_eq!(nrs.contains(&expect_ptrace), lvl >= 2, "ptrace only in strict level");
            assert!(nrs.contains(&if arch == "x86_64" { 313 } else { 273 }));
        }
        // the last syscall test must jump over the ALLOW and land on the final RET (deny)
        let p = seccomp_bpf(1, "aarch64"); let n = p.len() / 8;
        assert_eq!(p[(n - 3) * 8 + 2], 1);
    }
    #[test]
    fn mac_profile() {
        let s = macos_profile("/Users/u", "/Users/u/Library/Application Support/SPS", "/Users/u/Downloads");
        assert!(s.starts_with("(version 1)\n(allow default)") && s.contains("deny file-write* (subpath \"/Users/u\")") && s.contains("deny file-read* (subpath \"/Users/u/.ssh\")"));
        assert!(s.find("deny file-write*").unwrap() < s.find("allow file-write* (subpath \"/Users/u/Downloads\")").unwrap(), "later rules win in SBPL");
    }
}
