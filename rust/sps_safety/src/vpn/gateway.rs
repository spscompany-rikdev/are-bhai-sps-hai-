//! The local SOCKS5 gateway on 127.0.0.1. The browser always talks to this; what is behind it can change instantly.
//! Kill switch: with `block_all` set, every non-local connection is refused instead of going out directly.
use super::lock;
use super::proto::{self, Request, Upstream, CONNECT_TIMEOUT};
use std::io::{Read, Write};
use std::net::{Shutdown, TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::Duration;

const MAX_CONNECTIONS: usize = 1024;
const IDLE: Duration = Duration::from_secs(120);

pub struct Shared {
    upstream: Mutex<Option<Upstream>>,
    block_all: AtomicBool,
    stop: AtomicBool,
    active: AtomicUsize,
    pub bytes_up: AtomicU64,
    pub bytes_down: AtomicU64,
    pub refused: AtomicU64,
}

pub struct Gateway {
    sh: Arc<Shared>,
    port: Mutex<u16>,
}

struct ActiveGuard(Arc<Shared>);
impl Drop for ActiveGuard {
    fn drop(&mut self) {
        self.0.active.fetch_sub(1, Relaxed);
    }
}

impl Gateway {
    pub fn new() -> Gateway {
        Gateway {
            sh: Arc::new(Shared {
                upstream: Mutex::new(None),
                block_all: AtomicBool::new(false),
                stop: AtomicBool::new(false),
                active: AtomicUsize::new(0),
                bytes_up: AtomicU64::new(0),
                bytes_down: AtomicU64::new(0),
                refused: AtomicU64::new(0),
            }),
            port: Mutex::new(0),
        }
    }

    /// Starts listening (once). Returns the port.
    pub fn start(&self) -> std::io::Result<u16> {
        let mut p = lock(&self.port);
        if *p != 0 {
            return Ok(*p);
        }
        let l = TcpListener::bind(("127.0.0.1", 0))?;
        let port = l.local_addr()?.port();
        l.set_nonblocking(true)?;
        let sh = Arc::clone(&self.sh);
        thread::Builder::new().name("sps-vpn-gateway".into()).spawn(move || accept_loop(l, sh))?;
        *p = port;
        Ok(port)
    }

    pub fn port(&self) -> u16 {
        *lock(&self.port)
    }
    pub fn stop(&self) {
        self.sh.stop.store(true, Relaxed);
    }
    pub fn set_upstream(&self, up: Option<Upstream>) {
        *lock(&self.sh.upstream) = up;
    }
    pub fn set_block_all(&self, on: bool) {
        self.sh.block_all.store(on, Relaxed);
    }
    pub fn blocking(&self) -> bool {
        self.sh.block_all.load(Relaxed)
    }
    pub fn has_upstream(&self) -> bool {
        lock(&self.sh.upstream).is_some()
    }
    pub fn stats(&self) -> (u64, u64, u64) {
        (self.sh.bytes_up.load(Relaxed), self.sh.bytes_down.load(Relaxed), self.sh.refused.load(Relaxed))
    }
}

impl Default for Gateway {
    fn default() -> Self {
        Self::new()
    }
}

fn accept_loop(l: TcpListener, sh: Arc<Shared>) {
    while !sh.stop.load(Relaxed) {
        match l.accept() {
            Ok((c, _)) => {
                if sh.active.load(Relaxed) >= MAX_CONNECTIONS {
                    drop(c);
                    continue;
                }
                sh.active.fetch_add(1, Relaxed);
                let guard = ActiveGuard(Arc::clone(&sh));
                let sh2 = Arc::clone(&sh);
                if thread::Builder::new().name("sps-vpn-conn".into()).spawn(move || {
                    let _g = guard;
                    serve(c, sh2);
                }).is_err() {
                    // the guard moved into the closure that was never run: it is dropped with it
                }
            }
            Err(ref e) if e.kind() == std::io::ErrorKind::WouldBlock => thread::sleep(Duration::from_millis(15)),
            Err(_) => thread::sleep(Duration::from_millis(50)),
        }
    }
}

fn serve(mut c: TcpStream, sh: Arc<Shared>) {
    let _ = c.set_nonblocking(false);
    let _ = c.set_nodelay(true);
    let _ = c.set_read_timeout(Some(CONNECT_TIMEOUT));
    let _ = c.set_write_timeout(Some(CONNECT_TIMEOUT));
    let (host, port) = match proto::socks5_server_request(&mut c) {
        Ok(Request::Connect { host, port }) => (host, port),
        _ => return,
    };
    let local = proto::is_local_address(&host);
    if sh.block_all.load(Relaxed) && !local {
        sh.refused.fetch_add(1, Relaxed);
        let _ = c.write_all(&proto::reply(2)); // "not allowed by ruleset"
        return;
    }
    let up = if local { None } else { lock(&sh.upstream).clone() };
    let remote = match proto::open_upstream(up.as_ref(), &host, port, CONNECT_TIMEOUT) {
        Ok(s) => s,
        Err(_) => {
            let _ = c.write_all(&proto::reply(5));
            return;
        }
    };
    if c.write_all(&proto::reply(0)).is_err() {
        return;
    }
    relay(c, remote, &sh);
}

fn relay(a: TcpStream, b: TcpStream, sh: &Arc<Shared>) {
    let _ = a.set_read_timeout(Some(IDLE));
    let _ = b.set_read_timeout(Some(IDLE));
    let _ = a.set_write_timeout(Some(IDLE));
    let _ = b.set_write_timeout(Some(IDLE));
    let (a2, b2) = match (a.try_clone(), b.try_clone()) {
        (Ok(x), Ok(y)) => (x, y),
        _ => return,
    };
    let sh2 = Arc::clone(sh);
    let up = thread::Builder::new().name("sps-vpn-up".into()).spawn(move || pump(a2, b2, &sh2.bytes_up));
    pump(b, a, &sh.bytes_down);
    if let Ok(h) = up {
        let _ = h.join();
    }
}

/// Copies `from` -> `to` until either side ends; then both sockets are closed (the other direction stops too).
fn pump(mut from: TcpStream, mut to: TcpStream, counter: &AtomicU64) {
    let mut buf = [0u8; 16384];
    loop {
        match from.read(&mut buf) {
            Ok(0) | Err(_) => break,
            Ok(n) => {
                if to.write_all(&buf[..n]).is_err() {
                    break;
                }
                counter.fetch_add(n as u64, Relaxed);
            }
        }
    }
    let _ = from.shutdown(Shutdown::Both);
    let _ = to.shutdown(Shutdown::Both);
}

#[cfg(test)]
pub(crate) mod testutil {
    use super::super::proto::{socks5_server_request, Request};
    use std::io::{Read, Write};
    use std::net::{TcpListener, TcpStream};
    use std::thread;

    /// An echo server: returns its port.
    pub fn echo_server() -> u16 {
        let l = TcpListener::bind(("127.0.0.1", 0)).unwrap();
        let port = l.local_addr().unwrap().port();
        thread::spawn(move || {
            for c in l.incoming() {
                if let Ok(mut c) = c {
                    thread::spawn(move || {
                        let mut b = [0u8; 4096];
                        while let Ok(n) = c.read(&mut b) {
                            if n == 0 || c.write_all(&b[..n]).is_err() {
                                break;
                            }
                        }
                    });
                }
            }
        });
        port
    }

    /// A fake SOCKS5 proxy: records the requested destinations, then answers every connection with `answer` (or relays to the echo server when None).
    pub fn fake_socks5(answer: Option<&'static [u8]>, seen: std::sync::Arc<std::sync::Mutex<Vec<(String, u16)>>>) -> u16 {
        let l = TcpListener::bind(("127.0.0.1", 0)).unwrap();
        let port = l.local_addr().unwrap().port();
        thread::spawn(move || {
            for c in l.incoming() {
                let (mut c, seen) = match c {
                    Ok(c) => (c, seen.clone()),
                    Err(_) => continue,
                };
                thread::spawn(move || {
                    if let Ok(Request::Connect { host, port }) = socks5_server_request(&mut c) {
                        seen.lock().unwrap().push((host, port));
                        let _ = c.write_all(&[5, 0, 0, 1, 0, 0, 0, 0, 0, 0]);
                        match answer {
                            Some(a) => {
                                let mut b = [0u8; 2048];
                                let _ = c.read(&mut b);
                                let _ = c.write_all(a);
                            }
                            None => {
                                let mut b = [0u8; 4096];
                                while let Ok(n) = c.read(&mut b) {
                                    if n == 0 || c.write_all(&b[..n]).is_err() {
                                        break;
                                    }
                                }
                            }
                        }
                    }
                });
            }
        });
        port
    }

    /// Connects to a SOCKS5 server and asks for host:port. Returns the stream and the SOCKS reply code.
    pub fn socks_client(gw_port: u16, host: &str, port: u16) -> (TcpStream, u8) {
        let mut s = TcpStream::connect(("127.0.0.1", gw_port)).unwrap();
        s.set_read_timeout(Some(std::time::Duration::from_secs(10))).unwrap();
        s.write_all(&[5, 1, 0]).unwrap();
        let mut g = [0u8; 2];
        s.read_exact(&mut g).unwrap();
        let mut req = vec![5u8, 1, 0, 3, host.len() as u8];
        req.extend_from_slice(host.as_bytes());
        req.extend_from_slice(&port.to_be_bytes());
        s.write_all(&req).unwrap();
        let mut r = [0u8; 10];
        s.read_exact(&mut r).unwrap();
        (s, r[1])
    }
}

#[cfg(test)]
mod tests {
    use super::testutil::*;
    use super::*;
    use crate::vpn::proto::UpKind;

    fn up(port: u16) -> Upstream {
        Upstream { kind: UpKind::Socks5, host: "127.0.0.1".into(), port, user: None, password: None }
    }

    #[test]
    fn direct_connection_is_relayed_and_counted() {
        let echo = echo_server();
        let gw = Gateway::new();
        let port = gw.start().unwrap();
        assert_eq!(gw.start().unwrap(), port, "starting twice returns the same port");
        let (mut s, code) = socks_client(port, "127.0.0.1", echo);
        assert_eq!(code, 0);
        s.write_all(b"hello gateway").unwrap();
        let mut b = [0u8; 13];
        s.read_exact(&mut b).unwrap();
        assert_eq!(&b, b"hello gateway");
        // the relay adds to its counters just after it wrote the bytes, so give it a moment instead of racing it
        let mut counted = gw.stats();
        for _ in 0..200 {
            if counted == (13, 13, 0) { break; }
            std::thread::sleep(std::time::Duration::from_millis(10));
            counted = gw.stats();
        }
        assert_eq!(counted, (13, 13, 0));
        gw.stop();
    }

    #[test]
    fn traffic_goes_through_the_upstream_and_local_addresses_do_not() {
        let seen = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
        let proxy = fake_socks5(None, seen.clone());
        let echo = echo_server();
        let gw = Gateway::new();
        let port = gw.start().unwrap();
        gw.set_upstream(Some(up(proxy)));
        // a public name goes to the proxy (the fake relays to its own echo, so just check what it was asked for)
        let (mut s, code) = socks_client(port, "example.com", 443);
        assert_eq!(code, 0);
        s.write_all(b"x").unwrap();
        let mut b = [0u8; 1];
        s.read_exact(&mut b).unwrap();
        assert_eq!(seen.lock().unwrap().last().unwrap(), &("example.com".to_string(), 443));
        // a local address never touches the proxy
        let before = seen.lock().unwrap().len();
        let (mut l, code) = socks_client(port, "127.0.0.1", echo);
        assert_eq!(code, 0);
        l.write_all(b"y").unwrap();
        l.read_exact(&mut b).unwrap();
        assert_eq!(&b, b"y");
        assert_eq!(seen.lock().unwrap().len(), before, "local traffic bypasses the VPN");
        gw.stop();
    }

    #[test]
    fn kill_switch_refuses_public_but_not_local() {
        let echo = echo_server();
        let gw = Gateway::new();
        let port = gw.start().unwrap();
        gw.set_block_all(true);
        assert!(gw.blocking());
        let (_s, code) = socks_client(port, "example.com", 80);
        assert_eq!(code, 2, "not allowed by ruleset");
        assert_eq!(gw.stats().2, 1);
        let (mut l, code) = socks_client(port, "localhost", echo);
        assert_eq!(code, 0, "local addresses still work while blocked");
        l.write_all(b"z").unwrap();
        let mut b = [0u8; 1];
        l.read_exact(&mut b).unwrap();
        gw.set_block_all(false);
        assert!(!gw.blocking());
        gw.stop();
    }

    #[test]
    fn dead_upstream_gives_connection_refused_and_never_falls_back_to_direct() {
        let echo = echo_server();
        let dead = {
            let l = std::net::TcpListener::bind(("127.0.0.1", 0)).unwrap();
            l.local_addr().unwrap().port()
        };
        let gw = Gateway::new();
        let port = gw.start().unwrap();
        gw.set_upstream(Some(up(dead)));
        assert!(gw.has_upstream());
        // 8.8.8.8 is public: it must try the (dead) upstream and fail, not connect directly
        let (_s, code) = socks_client(port, "8.8.8.8", 53);
        assert_eq!(code, 5);
        let _ = echo;
        gw.set_upstream(None);
        assert!(!gw.has_upstream());
        gw.stop();
    }

    #[test]
    fn only_connect_is_served() {
        let gw = Gateway::new();
        let port = gw.start().unwrap();
        let mut s = TcpStream::connect(("127.0.0.1", port)).unwrap();
        s.set_read_timeout(Some(Duration::from_secs(5))).unwrap();
        s.write_all(&[5, 1, 0, 5, 3, 0, 1, 1, 1, 1, 0, 80]).unwrap();  // UDP ASSOCIATE
        let mut r = [0u8; 12];
        s.read_exact(&mut r).unwrap();
        assert_eq!(r[2 + 1], 7, "command not supported");
        gw.stop();
    }
}
