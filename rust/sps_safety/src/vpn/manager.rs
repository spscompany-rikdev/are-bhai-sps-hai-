//! State machine: off -> connecting -> connected | error. Safe to call from any thread; slow work (helpers, Tor) runs in worker threads.
use super::fetch;
use super::gateway::Gateway;
use super::helper::{self, Tunnel};
use super::lock;
use super::profile::{Kind, Server};
use super::proto::{self, UpKind, Upstream, CONNECT_TIMEOUT};
use crate::json::esc;
use std::collections::HashMap;
use std::io::{Read, Write};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::SeqCst};
use std::sync::Arc;
use std::sync::Mutex;
use std::thread;
use std::time::{Duration, Instant};

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum St {
    Off,
    Connecting,
    Connected,
    Error,
}

impl St {
    pub fn tag(self) -> &'static str {
        match self {
            St::Off => "off",
            St::Connecting => "connecting",
            St::Connected => "connected",
            St::Error => "error",
        }
    }
}

const NOT_CONNECTED: &str = "Not connected - your own IP address is used.";

#[derive(Clone)]
pub struct Config {
    pub work_dir: PathBuf,
    pub helper_dirs: Vec<PathBuf>,
    /// "VPN support" is on: the browser sends everything to the gateway.
    pub enabled: bool,
    pub killswitch: bool,
}

struct State {
    st: St,
    message: String,
    server_id: String,
    server_name: String,
    exit_ip: String,
    exit_loc: String,
    exit_ms: u64,
    tunnel: Option<Tunnel>,
    fetch_msg: String,
}

#[derive(Clone)]
pub struct Entry {
    pub id: String,
    pub server: Server,
    /// Last measured delay in ms, 0 = unknown.
    pub last_ms: u64,
}

pub struct Manager {
    gw: Gateway,
    state: Mutex<State>,
    cfg: Mutex<Config>,
    gen: AtomicU64,
    auto_gen: AtomicU64,
    queue: Mutex<Vec<Entry>>,
    testing: AtomicBool,
    results: Mutex<HashMap<String, Option<u64>>>,
    fetching: AtomicBool,
}

/// (ip, country, ms) as seen by Cloudflare through `up`: proves where traffic leaves from.
pub fn exit_info(up: &Upstream) -> Result<(String, String, u64), String> {
    let t0 = Instant::now();
    let mut s = proto::open_upstream(Some(up), "1.1.1.1", 80, CONNECT_TIMEOUT).map_err(|e| e.to_string())?;
    let _ = s.set_read_timeout(Some(CONNECT_TIMEOUT));
    let _ = s.set_write_timeout(Some(CONNECT_TIMEOUT));
    s.write_all(b"GET /cdn-cgi/trace HTTP/1.1\r\nHost: 1.1.1.1\r\nConnection: close\r\n\r\n").map_err(|e| e.to_string())?;
    let mut data: Vec<u8> = Vec::new();
    let mut buf = [0u8; 2048];
    while data.len() < 8192 {
        match s.read(&mut buf) {
            Ok(0) | Err(_) => break,
            Ok(n) => data.extend_from_slice(&buf[..n]),
        }
    }
    if data.is_empty() {
        return Err("the server gave no answer".to_string());
    }
    let ms = t0.elapsed().as_millis() as u64;
    let text = String::from_utf8_lossy(&data).into_owned();
    let mut ip = "?".to_string();
    let mut loc = "?".to_string();
    for line in text.lines() {
        if let Some((k, v)) = line.split_once('=') {
            if k == "ip" {
                ip = v.trim().to_string();
            } else if k == "loc" {
                loc = v.trim().to_string();
            }
        }
    }
    Ok((ip, loc, ms))
}

impl Manager {
    pub fn new() -> Manager {
        Manager {
            gw: Gateway::new(),
            state: Mutex::new(State { st: St::Off, message: NOT_CONNECTED.to_string(), server_id: String::new(), server_name: String::new(), exit_ip: String::new(), exit_loc: String::new(), exit_ms: 0, tunnel: None, fetch_msg: String::new() }),
            cfg: Mutex::new(Config { work_dir: PathBuf::from("."), helper_dirs: Vec::new(), enabled: false, killswitch: true }),
            gen: AtomicU64::new(0),
            auto_gen: AtomicU64::new(0),
            queue: Mutex::new(Vec::new()),
            testing: AtomicBool::new(false),
            results: Mutex::new(HashMap::new()),
            fetching: AtomicBool::new(false),
        }
    }

    /// `block_until_connected`: with the kill switch on, start closed (no direct traffic) until the first connection works or is given up.
    pub fn configure(&self, work_dir: PathBuf, helper_dirs: Vec<PathBuf>, enabled: bool, killswitch: bool, block_until_connected: bool) {
        super::helper::reap_stale(&work_dir);   // once per start: stop helpers a crashed earlier run left behind
        *lock(&self.cfg) = Config { work_dir, helper_dirs, enabled, killswitch };
        if !enabled {
            self.gw.set_block_all(false);
        } else if killswitch && block_until_connected && !self.gw.has_upstream() {
            self.gw.set_block_all(true);
        }
    }

    /// Starts the gateway when needed and returns its port (0 when it could not start).
    pub fn gateway_port(&self) -> u16 {
        self.gw.start().unwrap_or(0)
    }

    fn teardown(&self, s: &mut State, keep_block: bool) -> Option<Tunnel> {
        self.gw.set_upstream(None);
        let enabled = lock(&self.cfg).enabled;
        self.gw.set_block_all(keep_block && enabled);
        s.tunnel.take()
    }

    fn ensure_helper(&self, name: &str, cfg: &Config, log: &dyn Fn(&str)) -> Result<PathBuf, String> {
        if let Some(p) = helper::find_helper(name, &cfg.helper_dirs, &cfg.work_dir) {
            return Ok(p);
        }
        log(&format!("downloading {} ...", name));
        let bin = cfg.work_dir.join("bin");
        let fetched = if name == "tor" { fetch::fetch_tor(&bin).map(|_| ()) } else { fetch::fetch_wireproxy(&bin).map(|_| ()) };
        match fetched {
            Ok(()) => helper::find_helper(name, &cfg.helper_dirs, &cfg.work_dir).ok_or_else(|| format!("The helper '{}' was not found.", name)),
            Err(e) => Err(format!("The helper '{}' is missing and could not be downloaded automatically ({}). Check your internet connection and try again.", name, e)),
        }
    }

    fn upstream_for(&self, server: &Server, log: &dyn Fn(&str)) -> Result<(Upstream, Option<Tunnel>), String> {
        match server.kind {
            Kind::Socks5 | Kind::Http => Ok((
                Upstream { kind: if server.kind == Kind::Http { UpKind::Http } else { UpKind::Socks5 }, host: server.host.clone(), port: server.port, user: server.user.clone(), password: server.password.clone() },
                None,
            )),
            Kind::Wireguard | Kind::Tor => {
                let cfg = lock(&self.cfg).clone();
                let t = if server.kind == Kind::Wireguard {
                    let exe = self.ensure_helper("wireproxy", &cfg, log)?;
                    Tunnel::start_wireguard(&server.conf, &exe, &cfg.work_dir)?
                } else {
                    let exe = self.ensure_helper("tor", &cfg, log)?;
                    log("Starting Tor ... this can take up to two minutes.");
                    Tunnel::start_tor(&exe, &cfg.work_dir)?
                };
                let port = t.port;
                Ok((Upstream { kind: UpKind::Socks5, host: "127.0.0.1".to_string(), port, user: None, password: None }, Some(t)))
            }
        }
    }

    /// Switches the state to "connecting" at once and returns this attempt's number.
    fn begin(&self, id: &str, server: &Server, manual: bool) -> u64 {
        if manual {
            self.auto_gen.fetch_add(1, SeqCst);
        }
        let gen = self.gen.fetch_add(1, SeqCst) + 1;
        let ks = lock(&self.cfg).killswitch;
        let old = {
            let mut s = lock(&self.state);
            let old = self.teardown(&mut s, ks);
            s.st = St::Connecting;
            s.message = format!("Connecting to {}…", server.name);
            s.server_id = id.to_string();
            s.server_name = server.name.clone();
            s.exit_ip.clear();
            s.exit_loc.clear();
            s.exit_ms = 0;
            old
        };
        if let Some(mut t) = old {
            t.stop();
        }
        gen
    }

    fn fail(&self, gen: u64, msg: String) {
        let ks = lock(&self.cfg).killswitch;
        let old = {
            let mut s = lock(&self.state);
            if self.gen.load(SeqCst) != gen {
                return;
            }
            let old = self.teardown(&mut s, ks);
            s.st = St::Error;
            s.message = if self.gw.blocking() { format!("{} Internet access from the browser is BLOCKED (kill switch).", msg) } else { msg };
            old
        };
        if let Some(mut t) = old {
            t.stop();
        }
    }

    fn run(self: &Arc<Self>, gen: u64, server: Server) -> bool {
        let me = Arc::clone(self);
        let log = move |m: &str| {
            let mut s = lock(&me.state);
            if me.gen.load(SeqCst) == gen {
                s.message = m.to_string();
            }
        };
        let (up, tunnel) = match self.upstream_for(&server, &log) {
            Ok(x) => x,
            Err(e) => {
                self.fail(gen, format!("Could not connect: {}", e));
                return false;
            }
        };
        let (ip, loc, ms) = match exit_info(&up) {
            Ok(x) => x,
            Err(e) => {
                if let Some(mut t) = tunnel {
                    t.stop();
                }
                self.fail(gen, format!("Could not connect: {}", e));
                return false;
            }
        };
        let has_tunnel;
        {
            let mut s = lock(&self.state);
            if self.gen.load(SeqCst) != gen {
                drop(s);
                if let Some(mut t) = tunnel {
                    t.stop(); // a newer request took over
                }
                return false;
            }
            self.gw.set_upstream(Some(up));
            self.gw.set_block_all(false);
            has_tunnel = tunnel.is_some();
            s.tunnel = tunnel;
            s.st = St::Connected;
            s.message = format!("Connected to {}  (exit {}, {}, {} ms)", server.name, ip, loc, ms);
            s.exit_ip = ip;
            s.exit_loc = loc;
            s.exit_ms = ms;
        }
        if has_tunnel {
            let me = Arc::clone(self);
            let _ = thread::Builder::new().name("sps-vpn-watchdog".into()).spawn(move || me.watchdog(gen));
        }
        true
    }

    fn watchdog(&self, gen: u64) {
        loop {
            thread::sleep(Duration::from_secs(2));
            if self.gen.load(SeqCst) != gen {
                return;
            }
            let (ks, enabled) = {
                let c = lock(&self.cfg);
                (c.killswitch, c.enabled)
            };
            let mut s = lock(&self.state);
            if self.gen.load(SeqCst) != gen {
                return;
            }
            let dead = match s.tunnel.as_mut() {
                Some(t) => !t.alive(),
                None => return,
            };
            if dead {
                self.gw.set_upstream(None);
                let block = ks && enabled;
                self.gw.set_block_all(block);
                if let Some(mut t) = s.tunnel.take() {
                    t.stop();
                }
                s.st = St::Error;
                s.message = format!("The connection was lost. {}", if block { "Internet access from the browser is BLOCKED (kill switch)." } else { "Your own IP is used again." });
                return;
            }
        }
    }

    /// Blocking connect (used by tests and the auto search).
    pub fn connect_blocking(self: &Arc<Self>, id: &str, server: Server, manual: bool) -> bool {
        let gen = self.begin(id, &server, manual);
        self.run(gen, server)
    }

    /// Starts a connection in the background; the state is "connecting" when this returns.
    pub fn connect(self: &Arc<Self>, id: &str, server: Server) {
        let gen = self.begin(id, &server, true);
        let me = Arc::clone(self);
        let _ = thread::Builder::new().name("sps-vpn-connect".into()).spawn(move || {
            me.run(gen, server);
        });
    }

    pub fn disconnect(&self) {
        self.auto_gen.fetch_add(1, SeqCst);
        self.gen.fetch_add(1, SeqCst);
        let old = {
            let mut s = lock(&self.state);
            let old = self.teardown(&mut s, false);
            s.st = St::Off;
            s.message = NOT_CONNECTED.to_string();
            s.server_id.clear();
            s.server_name.clear();
            s.exit_ip.clear();
            s.exit_loc.clear();
            s.exit_ms = 0;
            old
        };
        if let Some(mut t) = old {
            t.stop();
        }
    }

    pub fn shutdown(&self) {
        self.disconnect();
        self.gw.stop();
    }

    pub fn queue_clear(&self) {
        lock(&self.queue).clear();
    }
    pub fn queue_add(&self, e: Entry) {
        lock(&self.queue).push(e);
    }
    fn queue_copy(&self) -> Vec<Entry> {
        lock(&self.queue).clone()
    }

    /// Tries the queued servers, fastest known first (Tor last), and keeps the first that works.
    pub fn auto_start(self: &Arc<Self>) -> Result<(), String> {
        let mut list = self.queue_copy();
        if list.is_empty() {
            return Err("Add a server first.".to_string());
        }
        list.sort_by_key(|e| (e.server.kind == Kind::Tor, if e.last_ms == 0 { 99_999 } else { e.last_ms }));
        let ag = self.auto_gen.fetch_add(1, SeqCst) + 1;
        {
            let mut s = lock(&self.state);
            s.st = St::Connecting;
            s.message = "Looking for the best working server…".to_string();
        }
        let me = Arc::clone(self);
        let _ = thread::Builder::new().name("sps-vpn-auto".into()).spawn(move || {
            for e in list {
                if me.auto_gen.load(SeqCst) != ag {
                    return;
                }
                let gen = me.begin(&e.id, &e.server, false);
                {
                    let mut s = lock(&me.state);
                    if me.gen.load(SeqCst) == gen {
                        s.message = format!("Trying {}…", e.server.name);
                    }
                }
                if me.run(gen, e.server.clone()) {
                    return;
                }
            }
        });
        Ok(())
    }

    /// Delay in ms through that server, or None. Uses a temporary tunnel and never touches the live connection.
    pub fn test_server(&self, server: &Server) -> Option<u64> {
        let (up, tunnel) = self.upstream_for(server, &|_m: &str| {}).ok()?;
        let r = exit_info(&up).ok().map(|x| x.2);
        if let Some(mut t) = tunnel {
            t.stop();
        }
        r
    }

    pub fn test_start(self: &Arc<Self>) -> Result<(), String> {
        let list = self.queue_copy();
        if list.is_empty() {
            return Err("Add a server first.".to_string());
        }
        if self.testing.swap(true, SeqCst) {
            return Err("A test is already running.".to_string());
        }
        lock(&self.results).clear();
        let me = Arc::clone(self);
        let started = thread::Builder::new().name("sps-vpn-test".into()).spawn(move || {
            for e in list {
                let ms = me.test_server(&e.server);
                lock(&me.results).insert(e.id.clone(), ms);
            }
            me.testing.store(false, SeqCst);
        });
        if started.is_err() {
            self.testing.store(false, SeqCst);
            return Err("Could not start the test.".to_string());
        }
        Ok(())
    }

    /// Downloads "wireproxy" or "tor" in the background.
    pub fn fetch_helper(self: &Arc<Self>, name: &str) -> Result<(), String> {
        if name != "wireproxy" && name != "tor" {
            return Err("unknown helper".to_string());
        }
        if self.fetching.swap(true, SeqCst) {
            return Err("A download is already running.".to_string());
        }
        lock(&self.state).fetch_msg = format!("Downloading {} ...", name);
        let me = Arc::clone(self);
        let name = name.to_string();
        let started = thread::Builder::new().name("sps-vpn-fetch".into()).spawn(move || {
            let bin = lock(&me.cfg).work_dir.join("bin");
            let r = if name == "tor" { fetch::fetch_tor(&bin).map(|_| ()) } else { fetch::fetch_wireproxy(&bin).map(|_| ()) };
            lock(&me.state).fetch_msg = match r {
                Ok(()) => format!("{} is installed.", name),
                Err(e) => format!("Could not download {}: {}", name, e),
            };
            me.fetching.store(false, SeqCst);
        });
        if started.is_err() {
            self.fetching.store(false, SeqCst);
            return Err("Could not start the download.".to_string());
        }
        Ok(())
    }

    pub fn state_tag(&self) -> &'static str {
        lock(&self.state).st.tag()
    }
    pub fn blocking(&self) -> bool {
        self.gw.blocking()
    }
    pub fn has_upstream(&self) -> bool {
        self.gw.has_upstream()
    }

    pub fn status_json(&self) -> String {
        let s = lock(&self.state);
        let cfg = lock(&self.cfg).clone();
        let (up, down, refused) = self.gw.stats();
        let wp = helper::find_helper("wireproxy", &cfg.helper_dirs, &cfg.work_dir).is_some();
        let tor = helper::find_helper("tor", &cfg.helper_dirs, &cfg.work_dir).is_some();
        let results = lock(&self.results);
        let mut items: Vec<String> = results.iter().map(|(k, v)| format!("{}:{}", esc(k), match v { Some(ms) => ms.to_string(), None => "null".to_string() })).collect();
        items.sort();
        format!(
            "{{\"state\":\"{}\",\"message\":{},\"server\":{},\"serverName\":{},\"exitIp\":{},\"exitLoc\":{},\"exitMs\":{},\"port\":{},\"enabled\":{},\"killSwitch\":{},\"blocking\":{},\"up\":{},\"down\":{},\"refused\":{},\"testing\":{},\"results\":{{{}}},\"fetch\":{},\"fetching\":{},\"wireproxy\":{},\"tor\":{}}}",
            s.st.tag(), esc(&s.message), esc(&s.server_id), esc(&s.server_name), esc(&s.exit_ip), esc(&s.exit_loc), s.exit_ms, self.gw.port(), cfg.enabled, cfg.killswitch, self.gw.blocking(),
            up, down, refused, self.testing.load(SeqCst), items.join(","), esc(&s.fetch_msg), self.fetching.load(SeqCst), wp, tor
        )
    }
}

impl Default for Manager {
    fn default() -> Self {
        Self::new()
    }
}

#[cfg(test)]
mod tests {
    use super::super::gateway::testutil::*;
    use super::*;
    use std::sync::Arc;

    const TRACE: &[u8] = b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\nfl=1\nip=203.0.113.9\nloc=NL\n";

    fn tmp(tag: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("sps_vpn_mgr_{}_{}", tag, std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }
    fn proxy(port: u16) -> Server {
        Server { kind: Kind::Socks5, name: "Test".into(), host: "127.0.0.1".into(), port, user: None, password: None, conf: String::new(), endpoint: String::new() }
    }
    fn dead_port() -> u16 {
        let l = std::net::TcpListener::bind(("127.0.0.1", 0)).unwrap();
        l.local_addr().unwrap().port()
    }
    fn mgr(enabled: bool, ks: bool, block: bool) -> Arc<Manager> {
        let m = Arc::new(Manager::new());
        m.configure(tmp("m"), vec![], enabled, ks, block);
        m
    }
    fn seen() -> Arc<Mutex<Vec<(String, u16)>>> {
        Arc::new(Mutex::new(Vec::new()))
    }

    #[test]
    fn connect_shows_exit_and_routes_through_the_server() {
        let p = fake_socks5(Some(TRACE), seen());
        let m = mgr(true, true, false);
        assert!(m.connect_blocking("a", proxy(p), true));
        let j = m.status_json();
        assert!(j.contains("\"state\":\"connected\""), "{}", j);
        assert!(j.contains("\"exitIp\":\"203.0.113.9\"") && j.contains("\"exitLoc\":\"NL\""), "{}", j);
        assert!(j.contains("\"server\":\"a\"") && j.contains("Connected to Test"));
        assert!(m.has_upstream() && !m.blocking());
        m.shutdown();
    }

    #[test]
    fn disconnect_returns_to_direct() {
        let p = fake_socks5(Some(TRACE), seen());
        let m = mgr(true, true, false);
        assert!(m.connect_blocking("a", proxy(p), true));
        m.disconnect();
        assert_eq!(m.state_tag(), "off");
        assert!(!m.has_upstream() && !m.blocking(), "explicit disconnect means direct, not blocked");
        assert!(m.status_json().contains("Not connected"));
        m.shutdown();
    }

    #[test]
    fn failed_connection_keeps_the_kill_switch_closed() {
        let m = mgr(true, true, false);
        assert!(!m.connect_blocking("x", proxy(dead_port()), true));
        let j = m.status_json();
        assert!(j.contains("\"state\":\"error\"") && j.contains("Could not connect") && j.contains("BLOCKED"), "{}", j);
        assert!(m.blocking() && !m.has_upstream());
        m.disconnect();
        assert!(!m.blocking());
        m.shutdown();
    }

    #[test]
    fn without_the_kill_switch_a_failure_opens_the_gateway() {
        let m = mgr(true, false, false);
        assert!(!m.connect_blocking("x", proxy(dead_port()), true));
        assert!(!m.blocking());
        assert!(!m.status_json().contains("BLOCKED"));
        m.shutdown();
    }

    #[test]
    fn support_off_never_blocks() {
        let m = mgr(false, true, true);
        assert!(!m.blocking());
        assert!(!m.connect_blocking("x", proxy(dead_port()), true));
        assert!(!m.blocking(), "VPN support is off: the gateway is not in use, so nothing is blocked");
        m.shutdown();
    }

    #[test]
    fn start_closed_until_connected() {
        let m = mgr(true, true, true);
        assert!(m.blocking(), "kill switch + auto connect: closed at start");
        let p = fake_socks5(Some(TRACE), seen());
        assert!(m.connect_blocking("a", proxy(p), true));
        assert!(!m.blocking());
        m.shutdown();
        let m2 = mgr(true, false, true);
        assert!(!m2.blocking(), "no kill switch: open");
        m2.shutdown();
    }

    #[test]
    fn a_newer_connection_wins() {
        let p = fake_socks5(Some(TRACE), seen());
        let m = mgr(true, true, false);
        let gen1 = m.begin("old", &proxy(p), true);
        assert!(m.connect_blocking("new", proxy(p), true));
        assert!(!m.run(gen1, proxy(p)), "the older attempt is dropped");
        assert!(m.status_json().contains("\"server\":\"new\""));
        m.shutdown();
    }

    #[test]
    fn gateway_uses_the_connected_server() {
        let s = seen();
        let p = fake_socks5(Some(TRACE), s.clone());
        let m = mgr(true, true, false);
        let port = m.gateway_port();
        assert!(port > 0 && m.gateway_port() == port);
        assert!(m.connect_blocking("a", proxy(p), true));
        let (mut c, code) = socks_client(port, "example.org", 443);
        assert_eq!(code, 0);
        let mut b = [0u8; 4];
        let _ = c.write_all(b"ping");
        let _ = c.read(&mut b);
        assert!(s.lock().unwrap().iter().any(|(h, p)| h == "example.org" && *p == 443), "{:?}", s.lock().unwrap());
        m.disconnect();
        m.shutdown();
    }

    #[test]
    fn auto_connect_tries_fast_servers_first_and_skips_dead_ones() {
        let s = seen();
        let good = fake_socks5(Some(TRACE), s.clone());
        let m = mgr(true, true, false);
        m.queue_clear();
        m.queue_add(Entry { id: "dead".into(), server: proxy(dead_port()), last_ms: 5 });
        m.queue_add(Entry { id: "good".into(), server: proxy(good), last_ms: 50 });
        m.queue_add(Entry { id: "tor".into(), server: Server { kind: Kind::Tor, name: "Tor".into(), host: String::new(), port: 0, user: None, password: None, conf: String::new(), endpoint: String::new() }, last_ms: 1 });
        m.auto_start().unwrap();
        let end = Instant::now() + Duration::from_secs(20);
        while Instant::now() < end && m.state_tag() != "connected" {
            thread::sleep(Duration::from_millis(100));
        }
        assert_eq!(m.state_tag(), "connected");
        assert!(m.status_json().contains("\"server\":\"good\""));
        m.shutdown();
        let empty = mgr(true, true, false);
        assert!(empty.auto_start().is_err());
    }

    #[test]
    fn test_all_reports_delays_and_failures() {
        let good = fake_socks5(Some(TRACE), seen());
        let m = mgr(true, true, false);
        m.queue_clear();
        m.queue_add(Entry { id: "good".into(), server: proxy(good), last_ms: 0 });
        m.queue_add(Entry { id: "dead".into(), server: proxy(dead_port()), last_ms: 0 });
        m.test_start().unwrap();
        let end = Instant::now() + Duration::from_secs(30);
        while Instant::now() < end && m.testing.load(SeqCst) {
            thread::sleep(Duration::from_millis(100));
        }
        let j = m.status_json();
        assert!(j.contains("\"testing\":false"), "{}", j);
        assert!(j.contains("\"dead\":null") && j.contains("\"good\":"), "{}", j);
        assert!(!j.contains("\"good\":null"), "{}", j);
        assert_eq!(m.state_tag(), "off", "testing never changes the live connection");
        m.shutdown();
    }

    #[test]
    fn helper_downloads_validate_the_name() {
        let m = mgr(true, true, false);
        assert!(m.fetch_helper("evil").is_err());
        assert!(m.fetch_helper("").is_err());
        m.shutdown();
    }

    #[test]
    fn exit_info_parses_the_trace_and_rejects_silence() {
        let p = fake_socks5(Some(TRACE), seen());
        let up = Upstream { kind: UpKind::Socks5, host: "127.0.0.1".into(), port: p, user: None, password: None };
        let (ip, loc, _ms) = exit_info(&up).unwrap();
        assert_eq!((ip.as_str(), loc.as_str()), ("203.0.113.9", "NL"));
        let silent = fake_socks5(Some(b""), seen());
        let up2 = Upstream { kind: UpKind::Socks5, host: "127.0.0.1".into(), port: silent, user: None, password: None };
        assert!(exit_info(&up2).is_err());
        let dead = Upstream { kind: UpKind::Socks5, host: "127.0.0.1".into(), port: dead_port(), user: None, password: None };
        assert!(exit_info(&dead).is_err());
    }

    #[test]
    fn status_json_is_well_formed_and_escaped() {
        let m = mgr(true, true, false);
        m.queue_clear();
        let j = m.status_json();
        assert!(j.starts_with('{') && j.ends_with('}'));
        for key in ["state", "message", "server", "serverName", "exitIp", "exitLoc", "exitMs", "port", "enabled", "killSwitch", "blocking", "up", "down", "refused", "testing", "results", "fetch", "fetching", "wireproxy", "tor"] {
            assert!(j.contains(&format!("\"{}\":", key)), "missing {}", key);
        }
        m.shutdown();
    }
}
