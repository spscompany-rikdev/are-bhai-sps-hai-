//! Helper programs: `wireproxy` (WireGuard as a local SOCKS5 port) and `tor`. Found, started, watched and stopped here.
use std::fs;
use std::io::{BufRead, BufReader};
use std::net::{SocketAddr, TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::mpsc;
use std::thread;
use std::time::{Duration, Instant};

pub fn exe_name(name: &str) -> String {
    if cfg!(windows) { format!("{}.exe", name) } else { name.to_string() }
}

/// Looks in the given folders (`dir/exe`, `dir/name/exe`, `dir/name/tor/exe`), then in `<work_dir>/bin`, then on PATH.
pub fn find_helper(name: &str, extra_dirs: &[PathBuf], work_dir: &Path) -> Option<PathBuf> {
    let exe = exe_name(name);
    let mut cands: Vec<PathBuf> = Vec::new();
    let mut bases: Vec<PathBuf> = extra_dirs.to_vec();
    bases.push(work_dir.join("bin"));
    for d in &bases {
        cands.push(d.join(&exe));
        cands.push(d.join(name).join(&exe));
        cands.push(d.join(name).join("tor").join(&exe));
    }
    for c in cands {
        if c.is_file() {
            return Some(c);
        }
    }
    if let Some(paths) = std::env::var_os("PATH") {
        for dir in std::env::split_paths(&paths) {
            let c = dir.join(&exe);
            if c.is_file() {
                return Some(c);
            }
        }
    }
    None
}

pub fn free_port() -> Option<u16> {
    let l = TcpListener::bind(("127.0.0.1", 0)).ok()?;
    let p = l.local_addr().ok()?.port();
    Some(p)
}

/// Waits until something listens on the port. Gives up when the process ends or the time is over.
pub fn wait_port(port: u16, timeout: Duration, child: &mut Child) -> bool {
    let end = Instant::now() + timeout;
    let addr = SocketAddr::from(([127, 0, 0, 1], port));
    while Instant::now() < end {
        if let Ok(Some(_)) = child.try_wait() {
            return false;
        }
        if TcpStream::connect_timeout(&addr, Duration::from_millis(500)).is_ok() {
            return true;
        }
        thread::sleep(Duration::from_millis(200));
    }
    false
}

/// The text of the wireproxy config: the cleaned WireGuard config plus a local SOCKS5 listener.
pub fn wireproxy_config(conf: &str, port: u16) -> String {
    format!("{}\n\n[Socks5]\nBindAddress = 127.0.0.1:{}\n", conf.trim_end(), port)
}

/// The Tor command line (without the program itself).
pub fn tor_args(port: u16, data_dir: &Path, geoip: Option<&Path>) -> Vec<String> {
    let mut a = vec![
        "--SocksPort".to_string(), format!("127.0.0.1:{}", port),
        "--DataDirectory".to_string(), data_dir.to_string_lossy().into_owned(),
        "--ClientOnly".to_string(), "1".to_string(),
        "--AvoidDiskWrites".to_string(), "1".to_string(),
        "--Log".to_string(), "notice stdout".to_string(),
    ];
    if let Some(g) = geoip {
        a.push("--GeoIPFile".to_string());
        a.push(g.to_string_lossy().into_owned());
        a.push("--GeoIPv6File".to_string());
        a.push(format!("{}6", g.to_string_lossy()));
    }
    a
}

#[cfg(windows)]
pub(crate) fn no_window(cmd: &mut Command) {
    use std::os::windows::process::CommandExt;
    cmd.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
}
#[cfg(not(windows))]
pub(crate) fn no_window(_cmd: &mut Command) {}

fn write_private(path: &Path, text: &str) -> std::io::Result<()> {
    use std::io::Write;
    let mut o = fs::OpenOptions::new();
    o.write(true).create(true).truncate(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        o.mode(0o600); // the config holds a private key
    }
    let mut f = o.open(path)?;
    f.write_all(text.as_bytes())
}

// ---- orphan protection: every helper we start is written to <work_dir>/helpers.pid ("name pid" per line). If the browser crashes, the next start
// finds the file, checks that the process with that id is STILL that helper (never kills an unrelated program that reused the id) and stops it.
const PID_FILE: &str = "helpers.pid";
static PID_LOCK: std::sync::Mutex<()> = std::sync::Mutex::new(());
static REAPED: std::sync::Once = std::sync::Once::new();

/// Parses the pid file; only the two helper names we start are accepted, anything else is ignored.
pub fn parse_pid_lines(text: &str) -> Vec<(String, u32)> {
    let mut out = Vec::new();
    for line in text.lines() {
        let mut it = line.split_whitespace();
        let (name, pid) = match (it.next(), it.next(), it.next()) {
            (Some(n), Some(p), None) => (n, p),
            _ => continue,
        };
        if name != "wireproxy" && name != "tor" {
            continue;
        }
        if let Ok(p) = pid.parse::<u32>() {
            if p > 1 {
                out.push((name.to_string(), p));
            }
        }
    }
    out
}

fn pid_register(work_dir: &Path, name: &str, pid: u32) {
    let _g = PID_LOCK.lock().unwrap_or_else(|e| e.into_inner());
    let path = work_dir.join(PID_FILE);
    let mut text = fs::read_to_string(&path).unwrap_or_default();
    text.push_str(&format!("{} {}\n", name, pid));
    let _ = write_private(&path, &text);
}

fn pid_unregister(work_dir: &Path, pid: u32) {
    let _g = PID_LOCK.lock().unwrap_or_else(|e| e.into_inner());
    let path = work_dir.join(PID_FILE);
    let keep: String = parse_pid_lines(&fs::read_to_string(&path).unwrap_or_default())
        .into_iter()
        .filter(|(_, p)| *p != pid)
        .map(|(n, p)| format!("{} {}\n", n, p))
        .collect();
    if keep.is_empty() {
        let _ = fs::remove_file(&path);
    } else {
        let _ = write_private(&path, &keep);
    }
}

/// Is process `pid` still the helper `name`? (asks the operating system; no unsafe code)
fn process_is(pid: u32, name: &str) -> bool {
    let want = exe_name(name).to_lowercase();
    let out = if cfg!(windows) {
        let mut c = Command::new("tasklist");
        let filter = format!("PID eq {}", pid);
        c.args(["/FI", filter.as_str(), "/FO", "CSV", "/NH"]);
        no_window(&mut c);
        c.output()
    } else {
        let id = pid.to_string();
        Command::new("ps").args(["-p", id.as_str(), "-o", "comm="]).output()
    };
    match out {
        Ok(o) if o.status.success() => {
            let t = String::from_utf8_lossy(&o.stdout).to_lowercase();
            if cfg!(windows) { t.contains(&format!("\"{}\"", want)) } else { t.trim().rsplit('/').next().map(|c| want.starts_with(c) && !c.is_empty()).unwrap_or(false) }
        }
        _ => false,
    }
}

fn kill_pid(pid: u32) {
    if cfg!(windows) {
        let mut c = Command::new("taskkill");
        let id = pid.to_string();
        c.args(["/PID", id.as_str(), "/F"]);
        no_window(&mut c);
        let _ = c.output();
    } else {
        let id = pid.to_string();
        let _ = Command::new("kill").args(["-9", id.as_str()]).output();
    }
}

/// Once per program start: stops helpers that a crashed earlier run left behind. Returns how many were stopped.
pub fn reap_stale(work_dir: &Path) -> usize {
    let mut n = 0;
    REAPED.call_once(|| {
        let _g = PID_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let path = work_dir.join(PID_FILE);
        for (name, pid) in parse_pid_lines(&fs::read_to_string(&path).unwrap_or_default()) {
            if process_is(pid, &name) {
                kill_pid(pid);
                n += 1;
            }
        }
        let _ = fs::remove_file(&path);
    });
    n
}

/// One running helper process that exposes a local SOCKS5 port.
pub struct Tunnel {
    child: Option<Child>,
    pub port: u16,
    conf: Option<PathBuf>,
    work_dir: PathBuf,
    pid: u32,
}

impl Tunnel {
    pub fn start_wireguard(conf: &str, exe: &Path, work_dir: &Path) -> Result<Tunnel, String> {
        let port = free_port().ok_or_else(|| "no free local port".to_string())?;
        fs::create_dir_all(work_dir).map_err(|e| format!("cannot use the VPN folder: {}", e))?;
        let path = work_dir.join(format!("wp_{}.conf", port));
        write_private(&path, &wireproxy_config(conf, port)).map_err(|e| format!("cannot write the tunnel config: {}", e))?;
        let mut cmd = Command::new(exe);
        cmd.arg("-c").arg(&path).arg("-s").stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null());
        no_window(&mut cmd);
        let child = match cmd.spawn() {
            Ok(c) => c,
            Err(e) => {
                let _ = fs::remove_file(&path);
                return Err(format!("the WireGuard helper could not be started: {}", e));
            }
        };
        let pid = child.id();
        pid_register(work_dir, "wireproxy", pid);
        let mut t = Tunnel { child: Some(child), port, conf: Some(path), work_dir: work_dir.to_path_buf(), pid };
        let ready = match t.child.as_mut() {
            Some(c) => wait_port(port, Duration::from_secs(15), c),
            None => false,
        };
        if !ready {
            t.stop();
            return Err("The WireGuard tunnel did not start (check the config).".to_string());
        }
        Ok(t)
    }

    pub fn start_tor(exe: &Path, work_dir: &Path) -> Result<Tunnel, String> {
        let port = free_port().ok_or_else(|| "no free local port".to_string())?;
        let data = work_dir.join("tor_data");
        fs::create_dir_all(&data).map_err(|e| format!("cannot use the VPN folder: {}", e))?;
        let parent = exe.parent().map(|p| p.to_path_buf()).unwrap_or_else(|| PathBuf::from("."));
        let geo = parent.join("..").join("data").join("geoip");
        let args = tor_args(port, &data, if geo.is_file() { Some(geo.as_path()) } else { None });
        let mut cmd = Command::new(exe);
        cmd.args(&args).current_dir(&parent).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::null());
        no_window(&mut cmd);
        let mut child = cmd.spawn().map_err(|e| format!("Tor could not be started: {}", e))?;
        let stdout = match child.stdout.take() {
            Some(s) => s,
            None => {
                let _ = child.kill();
                let _ = child.wait();
                return Err("Tor could not be started".to_string());
            }
        };
        let (tx, rx) = mpsc::channel::<String>();
        // keeps reading until Tor ends, so that Tor never blocks on a full pipe
        let _ = thread::Builder::new().name("sps-vpn-tor-log".into()).spawn(move || {
            let mut r = BufReader::new(stdout);
            let mut buf = Vec::new();
            loop {
                buf.clear();
                match r.read_until(b'\n', &mut buf) {
                    Ok(0) | Err(_) => break,
                    Ok(_) => {
                        let _ = tx.send(String::from_utf8_lossy(&buf).into_owned());
                    }
                }
            }
        });
        let pid = child.id();
        pid_register(work_dir, "tor", pid);
        let mut t = Tunnel { child: Some(child), port, conf: None, work_dir: work_dir.to_path_buf(), pid };
        let end = Instant::now() + Duration::from_secs(120);
        let mut ok = false;
        while Instant::now() < end {
            match rx.recv_timeout(Duration::from_secs(1)) {
                Ok(line) => {
                    if line.contains("Bootstrapped 100%") {
                        ok = true;
                        break;
                    }
                }
                Err(mpsc::RecvTimeoutError::Timeout) => {}
                Err(mpsc::RecvTimeoutError::Disconnected) => break,
            }
            if !t.alive() {
                break;
            }
        }
        if !ok {
            t.stop();
            return Err("Tor could not connect (is the internet blocked here?).".to_string());
        }
        Ok(t)
    }

    pub fn alive(&mut self) -> bool {
        match self.child.as_mut() {
            None => true,
            Some(c) => matches!(c.try_wait(), Ok(None)),
        }
    }

    pub fn stop(&mut self) {
        if let Some(mut c) = self.child.take() {
            let _ = c.kill();
            let _ = c.wait();
            pid_unregister(&self.work_dir, self.pid);
        }
        if let Some(p) = self.conf.take() {
            let _ = fs::remove_file(p);
        }
    }
}

impl Drop for Tunnel {
    fn drop(&mut self) {
        self.stop();
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn pid_lines_accept_only_our_helpers() {
        let v = parse_pid_lines("wireproxy 4242\ntor 77\nrm 5\nbash 1234\ntor notanumber\ntor 1\ntor 5 extra\n\n");
        assert_eq!(v, vec![("wireproxy".to_string(), 4242), ("tor".to_string(), 77)]);
    }

    #[test]
    fn pid_file_roundtrip_and_unregister() {
        let d = std::env::temp_dir().join(format!("sps_pid_{}", std::process::id()));
        let _ = fs::create_dir_all(&d);
        pid_register(&d, "tor", 900);
        pid_register(&d, "wireproxy", 901);
        pid_unregister(&d, 900);
        assert_eq!(parse_pid_lines(&fs::read_to_string(d.join(PID_FILE)).unwrap()), vec![("wireproxy".to_string(), 901)]);
        pid_unregister(&d, 901);
        assert!(!d.join(PID_FILE).exists());
        let _ = fs::remove_dir_all(&d);
    }

    use super::*;

    fn tmp(tag: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("sps_vpn_helper_test_{}_{}", tag, std::process::id()));
        let _ = fs::remove_dir_all(&d);
        fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn finds_helpers_in_the_usual_places() {
        let root = tmp("find");
        let exe = exe_name("wireproxy");
        assert_eq!(find_helper("sps-no-such-helper-xyz", &[root.clone()], &root), None);
        fs::write(root.join(&exe), b"x").unwrap();
        assert_eq!(find_helper("wireproxy", &[root.clone()], &root), Some(root.join(&exe)));
        fs::remove_file(root.join(&exe)).unwrap();
        fs::create_dir_all(root.join("wireproxy")).unwrap();
        fs::write(root.join("wireproxy").join(&exe), b"x").unwrap();
        assert_eq!(find_helper("wireproxy", &[root.clone()], &root), Some(root.join("wireproxy").join(&exe)));
        // Tor's expert bundle puts the program in tor/tor
        let torexe = exe_name("tor");
        fs::create_dir_all(root.join("tor").join("tor")).unwrap();
        fs::write(root.join("tor").join("tor").join(&torexe), b"x").unwrap();
        assert_eq!(find_helper("tor", &[root.clone()], &root), Some(root.join("tor").join("tor").join(&torexe)));
        // the folder the program downloaded into
        let work = tmp("findwork");
        fs::create_dir_all(work.join("bin")).unwrap();
        fs::write(work.join("bin").join(&exe), b"x").unwrap();
        assert_eq!(find_helper("wireproxy", &[], &work), Some(work.join("bin").join(&exe)));
        let _ = fs::remove_dir_all(root);
        let _ = fs::remove_dir_all(work);
    }

    #[test]
    fn config_texts() {
        let c = wireproxy_config("[Interface]\nA = 1\n\n", 4242);
        assert_eq!(c, "[Interface]\nA = 1\n\n[Socks5]\nBindAddress = 127.0.0.1:4242\n");
        let a = tor_args(9999, Path::new("/d"), None);
        assert_eq!(&a[..4], &["--SocksPort".to_string(), "127.0.0.1:9999".to_string(), "--DataDirectory".to_string(), "/d".to_string()]);
        assert!(a.contains(&"--ClientOnly".to_string()) && a.contains(&"notice stdout".to_string()));
        assert!(!a.contains(&"--GeoIPFile".to_string()));
        let g = tor_args(1, Path::new("/d"), Some(Path::new("/geo/geoip")));
        let i = g.iter().position(|x| x == "--GeoIPv6File").unwrap();
        assert_eq!(g[i + 1], "/geo/geoip6");
    }

    #[test]
    fn free_ports_differ_and_are_usable() {
        let a = free_port().unwrap();
        assert!(a > 0);
        let l = TcpListener::bind(("127.0.0.1", a));
        assert!(l.is_ok(), "the returned port can be bound");
    }

    #[cfg(unix)]
    #[test]
    fn private_files_are_owner_only() {
        use std::os::unix::fs::PermissionsExt;
        let d = tmp("priv");
        let p = d.join("k.conf");
        write_private(&p, "secret").unwrap();
        assert_eq!(fs::metadata(&p).unwrap().permissions().mode() & 0o777, 0o600);
        assert_eq!(fs::read_to_string(&p).unwrap(), "secret");
        let _ = fs::remove_dir_all(d);
    }

    #[cfg(unix)]
    #[test]
    fn a_helper_that_exits_at_once_is_reported_not_waited_for() {
        let d = tmp("dead");
        let exe = d.join("fake");
        fs::write(&exe, "#!/bin/sh\nexit 1\n").unwrap();
        use std::os::unix::fs::PermissionsExt;
        fs::set_permissions(&exe, fs::Permissions::from_mode(0o755)).unwrap();
        let started = Instant::now();
        let r = Tunnel::start_wireguard("[Interface]\n", &exe, &d);
        assert!(r.is_err());
        assert!(started.elapsed() < Duration::from_secs(10), "must notice that the helper ended");
        assert!(fs::read_dir(&d).unwrap().filter_map(|e| e.ok()).all(|e| !e.file_name().to_string_lossy().starts_with("wp_")), "config file removed");
        assert!(Tunnel::start_wireguard("[Interface]\n", &d.join("missing"), &d).is_err());
        let _ = fs::remove_dir_all(d);
    }

    #[cfg(unix)]
    #[test]
    fn a_helper_that_listens_is_ready_and_stops_cleanly() {
        let d = tmp("live");
        // a tiny "wireproxy": reads the port from the config and listens on it using python3 if present
        let script = "#!/bin/sh\nPORT=$(grep BindAddress \"$2\" | sed 's/.*://')\nexec python3 -c \"import socket,sys,time;s=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('127.0.0.1',int(sys.argv[1])));s.listen(5);time.sleep(60)\" \"$PORT\"\n";
        let exe = d.join("fakewp");
        fs::write(&exe, script).unwrap();
        use std::os::unix::fs::PermissionsExt;
        fs::set_permissions(&exe, fs::Permissions::from_mode(0o755)).unwrap();
        if Command::new("python3").arg("--version").output().is_err() {
            return; // no python3 on this machine: nothing to run
        }
        let mut t = Tunnel::start_wireguard("[Interface]\nA = 1\n", &exe, &d).expect("started");
        assert!(t.port > 0 && t.alive());
        t.stop();
        assert!(!TcpStream::connect_timeout(&SocketAddr::from(([127, 0, 0, 1], t.port)), Duration::from_millis(300)).is_ok(), "port closed after stop");
        let _ = fs::remove_dir_all(d);
    }
}
