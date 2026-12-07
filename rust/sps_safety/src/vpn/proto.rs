//! SOCKS5 and HTTP-CONNECT, on any `Read + Write` stream (so they are tested without sockets).
//! Client side: ask an upstream proxy to connect to a destination (the proxy resolves names: no DNS leak).
//! Server side: understand the browser's SOCKS5 request. Only CONNECT (TCP) is supported; UDP is not tunnelled.
use crate::vault::b64e;
use std::io::{self, Read, Write};
use std::net::{IpAddr, Ipv4Addr, Ipv6Addr, SocketAddr, TcpStream, ToSocketAddrs};
use std::time::Duration;

pub const CONNECT_TIMEOUT: Duration = Duration::from_secs(12);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum UpKind {
    Socks5,
    Http,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Upstream {
    pub kind: UpKind,
    pub host: String,
    pub port: u16,
    pub user: Option<String>,
    pub password: Option<String>,
}

#[derive(Debug, PartialEq, Eq)]
pub enum Request {
    Connect { host: String, port: u16 },
    /// A command other than CONNECT (answered with "command not supported").
    Unsupported,
    /// Not SOCKS5, or an address we refuse.
    Bad,
}

fn fail<T>(msg: &str) -> io::Result<T> {
    Err(io::Error::other(msg.to_string()))
}

fn read_vec<R: Read>(r: &mut R, n: usize) -> io::Result<Vec<u8>> {
    let mut v = vec![0u8; n];
    r.read_exact(&mut v)?;
    Ok(v)
}

fn unbracket(h: &str) -> &str {
    h.trim_matches(|c| c == '[' || c == ']')
}

/// The standard SOCKS5 answer: `code` 0 = succeeded, 2 = not allowed, 5 = refused, 7 = command not supported, 8 = address type not supported.
pub fn reply(code: u8) -> [u8; 10] {
    [5, code, 0, 1, 0, 0, 0, 0, 0, 0]
}

/// True for loopback, private, link-local and local names: these never go through the VPN.
pub fn is_local_address(host: &str) -> bool {
    let h = unbracket(host.trim()).to_lowercase();
    if h.is_empty() || h == "localhost" || h.ends_with(".local") || h.ends_with(".localhost") || h.ends_with(".internal") {
        return true;
    }
    match h.parse::<IpAddr>() {
        Ok(IpAddr::V4(a)) => local_v4(a),
        Ok(IpAddr::V6(a)) => match a.to_ipv4_mapped() {
            Some(m) => local_v4(m),
            None => a.is_loopback() || a.is_unspecified() || a.is_multicast() || a.is_unique_local() || a.is_unicast_link_local(),
        },
        Err(_) => false,
    }
}

fn local_v4(a: Ipv4Addr) -> bool {
    a.is_loopback() || a.is_private() || a.is_link_local() || a.is_multicast() || a.is_unspecified() || a.is_broadcast()
}

/// Asks a SOCKS5 proxy (on `s`) to connect to `host:port`. Optional user/password login.
pub fn socks5_connect_handshake<S: Read + Write>(s: &mut S, host: &str, port: u16, user: Option<&str>, pass: Option<&str>) -> io::Result<()> {
    if user.is_some() {
        s.write_all(&[5, 2, 0, 2])?;
    } else {
        s.write_all(&[5, 1, 0])?;
    }
    let m = read_vec(s, 2)?;
    if m[0] != 5 || m[1] == 0xFF {
        return fail("SOCKS5 proxy refused the login method");
    }
    if m[1] == 2 {
        let u = user.unwrap_or("").as_bytes();
        let p = pass.unwrap_or("").as_bytes();
        if u.len() > 255 || p.len() > 255 {
            return fail("SOCKS5 user name or password is too long");
        }
        let mut msg = vec![1u8, u.len() as u8];
        msg.extend_from_slice(u);
        msg.push(p.len() as u8);
        msg.extend_from_slice(p);
        s.write_all(&msg)?;
        let r = read_vec(s, 2)?;
        if r[1] != 0 {
            return fail("SOCKS5 login failed");
        }
    } else if m[1] != 0 {
        return fail("SOCKS5 proxy chose a login method that was not offered");
    }
    let h = unbracket(host);
    let mut req = vec![5u8, 1, 0];
    match h.parse::<IpAddr>() {
        Ok(IpAddr::V4(a)) => {
            req.push(1);
            req.extend_from_slice(&a.octets());
        }
        Ok(IpAddr::V6(a)) => {
            req.push(4);
            req.extend_from_slice(&a.octets());
        }
        Err(_) => {
            // browsers send punycode, so names are ASCII; anything else cannot be sent
            if h.is_empty() || h.len() > 255 || !h.is_ascii() {
                return fail("this host name cannot be sent to a SOCKS5 proxy");
            }
            req.push(3);
            req.push(h.len() as u8);
            req.extend_from_slice(h.as_bytes());
        }
    }
    req.extend_from_slice(&port.to_be_bytes());
    s.write_all(&req)?;
    let hdr = read_vec(s, 4)?;
    if hdr[0] != 5 || hdr[1] != 0 {
        return fail(&format!("SOCKS5 connect failed (code {})", hdr[1]));
    }
    let skip = match hdr[3] {
        1 => 4,
        4 => 16,
        3 => read_vec(s, 1)?[0] as usize,
        _ => return fail("SOCKS5 proxy sent an unknown address type"),
    };
    read_vec(s, skip + 2)?;
    Ok(())
}

/// Asks an HTTP proxy (on `s`) for a CONNECT tunnel to `host:port`. Optional Basic login.
pub fn http_connect_handshake<S: Read + Write>(s: &mut S, host: &str, port: u16, user: Option<&str>, pass: Option<&str>) -> io::Result<()> {
    let h = unbracket(host);
    if h.is_empty() || h.bytes().any(|c| c <= b' ' || c == 0x7f) {
        return fail("bad host name for an HTTP proxy");
    }
    if user.is_some_and(|u| u.bytes().any(|c| c < b' ' || c == 0x7f)) || pass.is_some_and(|p| p.bytes().any(|c| c < b' ' || c == 0x7f)) {
        return fail("bad characters in the proxy login");
    }
    let hostport = if h.contains(':') { format!("[{}]:{}", h, port) } else { format!("{}:{}", h, port) };
    let mut req = format!("CONNECT {hp} HTTP/1.1\r\nHost: {hp}\r\n", hp = hostport);
    if let Some(u) = user {
        let cred = format!("{}:{}", u, pass.unwrap_or(""));
        req.push_str(&format!("Proxy-Authorization: Basic {}\r\n", b64e(cred.as_bytes())));
    }
    req.push_str("\r\n");
    s.write_all(req.as_bytes())?;
    // The answer is read byte by byte so that no byte of the tunnel itself is consumed.
    let mut head: Vec<u8> = Vec::new();
    let mut one = [0u8; 1];
    while head.len() < 8192 {
        if s.read(&mut one)? == 0 {
            break;
        }
        head.push(one[0]);
        if head.ends_with(b"\r\n\r\n") {
            break;
        }
    }
    let text = String::from_utf8_lossy(&head).into_owned();
    let first = text.lines().next().unwrap_or("").trim().to_string();
    let mut parts = first.split_whitespace();
    let version = parts.next().unwrap_or("");
    let code = parts.next().unwrap_or("");
    if !version.starts_with("HTTP/1.") || code != "200" {
        return fail(&format!("HTTP proxy refused: {}", first.chars().take(60).collect::<String>()));
    }
    Ok(())
}

/// Reads the browser's SOCKS5 greeting and request. Answers the greeting itself (no login).
pub fn socks5_server_request<S: Read + Write>(s: &mut S) -> io::Result<Request> {
    let g = read_vec(s, 2)?;
    if g[0] != 5 {
        return Ok(Request::Bad);
    }
    let methods = read_vec(s, g[1] as usize)?;
    if !methods.contains(&0) {
        s.write_all(&[5, 0xFF])?;
        return Ok(Request::Bad);
    }
    s.write_all(&[5, 0])?;
    let h = read_vec(s, 4)?;
    if h[0] != 5 {
        return Ok(Request::Bad);
    }
    if h[1] != 1 {
        s.write_all(&reply(7))?;
        return Ok(Request::Unsupported);
    }
    let host = match h[3] {
        1 => {
            let b = read_vec(s, 4)?;
            Ipv4Addr::new(b[0], b[1], b[2], b[3]).to_string()
        }
        3 => {
            let len = read_vec(s, 1)?[0] as usize;
            let b = read_vec(s, len)?;
            let name = String::from_utf8_lossy(&b).into_owned();
            if name.is_empty() || name.bytes().any(|c| c <= b' ' || c == 0x7f) {
                s.write_all(&reply(8))?;
                return Ok(Request::Bad);
            }
            name
        }
        4 => {
            let b = read_vec(s, 16)?;
            let mut a = [0u8; 16];
            a.copy_from_slice(&b);
            Ipv6Addr::from(a).to_string()
        }
        _ => {
            s.write_all(&reply(8))?;
            return Ok(Request::Bad);
        }
    };
    let p = read_vec(s, 2)?;
    Ok(Request::Connect { host, port: u16::from_be_bytes([p[0], p[1]]) })
}

/// Opens a TCP connection, trying every address of the name.
pub fn connect_tcp(host: &str, port: u16, timeout: Duration) -> io::Result<TcpStream> {
    let h = unbracket(host);
    let addrs: Vec<SocketAddr> = (h, port).to_socket_addrs()?.collect();
    let mut last = io::Error::other("no address found");
    for a in addrs {
        match TcpStream::connect_timeout(&a, timeout) {
            Ok(s) => {
                let _ = s.set_nodelay(true);
                return Ok(s);
            }
            Err(e) => last = e,
        }
    }
    Err(last)
}

/// `up` = None connects directly; otherwise through that proxy.
pub fn open_upstream(up: Option<&Upstream>, host: &str, port: u16, timeout: Duration) -> io::Result<TcpStream> {
    match up {
        None => connect_tcp(host, port, timeout),
        Some(u) => {
            let mut s = connect_tcp(&u.host, u.port, timeout)?;
            s.set_read_timeout(Some(timeout))?;
            s.set_write_timeout(Some(timeout))?;
            match u.kind {
                UpKind::Http => http_connect_handshake(&mut s, host, port, u.user.as_deref(), u.password.as_deref())?,
                UpKind::Socks5 => socks5_connect_handshake(&mut s, host, port, u.user.as_deref(), u.password.as_deref())?,
            }
            s.set_read_timeout(None)?;
            s.set_write_timeout(None)?;
            Ok(s)
        }
    }
}

#[cfg(test)]
pub(crate) mod testutil {
    use std::io::{self, Cursor, Read, Write};

    /// In-memory stream: reads come from `input`, writes are collected in `output`.
    pub struct Duplex {
        pub input: Cursor<Vec<u8>>,
        pub output: Vec<u8>,
    }
    impl Duplex {
        pub fn new(input: &[u8]) -> Duplex {
            Duplex { input: Cursor::new(input.to_vec()), output: Vec::new() }
        }
    }
    impl Read for Duplex {
        fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
            self.input.read(buf)
        }
    }
    impl Write for Duplex {
        fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
            self.output.extend_from_slice(buf);
            Ok(buf.len())
        }
        fn flush(&mut self) -> io::Result<()> {
            Ok(())
        }
    }
}

#[cfg(test)]
mod tests {
    use super::testutil::Duplex;
    use super::*;

    #[test]
    fn local_addresses() {
        for h in ["localhost", "LOCALHOST", "", "127.0.0.1", "127.8.9.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.1.1", "169.254.1.1", "224.0.0.1", "0.0.0.0", "255.255.255.255",
                  "::1", "[::1]", "::", "fe80::1", "fc00::1", "fd12:3456::1", "ff02::1", "::ffff:127.0.0.1", "::ffff:192.168.0.9", "printer.local", "x.localhost", "db.internal", "  127.0.0.1  "] {
            assert!(is_local_address(h), "{:?} must be local", h);
        }
        for h in ["example.com", "8.8.8.8", "1.1.1.1", "172.32.0.1", "172.15.0.1", "100.64.0.1", "2001:4860:4860::8888", "::ffff:8.8.8.8", "locally.com", "notlocal", "internal.example.com", "[2606:4700::1111]"] {
            assert!(!is_local_address(h), "{:?} must not be local", h);
        }
    }

    #[test]
    fn socks5_client_without_login() {
        let mut d = Duplex::new(&[5, 0, 5, 0, 0, 1, 1, 2, 3, 4, 0x1F, 0x90]);
        socks5_connect_handshake(&mut d, "example.com", 443, None, None).unwrap();
        let mut want = vec![5, 1, 0, 5, 1, 0, 3, 11];
        want.extend_from_slice(b"example.com");
        want.extend_from_slice(&[0x01, 0xBB]);
        assert_eq!(d.output, want);
    }

    #[test]
    fn socks5_client_ip_destinations() {
        let mut d = Duplex::new(&[5, 0, 5, 0, 0, 1, 0, 0, 0, 0, 0, 0]);
        socks5_connect_handshake(&mut d, "93.184.216.34", 80, None, None).unwrap();
        assert_eq!(&d.output[3..], &[5, 1, 0, 1, 93, 184, 216, 34, 0, 80]);
        let mut reply_v6 = vec![5u8, 0, 5, 0, 0, 4];
        reply_v6.extend_from_slice(&[0u8; 18]);  // 16 address bytes + 2 port bytes
        let mut d = Duplex::new(&reply_v6);
        socks5_connect_handshake(&mut d, "[::1]", 80, None, None).unwrap();
        let mut want = vec![5u8, 1, 0, 4];
        want.extend_from_slice(&[0u8; 15]);
        want.extend_from_slice(&[1, 0, 80]);
        assert_eq!(&d.output[3..], &want[..]);
    }

    #[test]
    fn socks5_client_with_login() {
        let mut d = Duplex::new(&[5, 2, 1, 0, 5, 0, 0, 3, 1, b'x', 0, 0, 0, 0]);
        socks5_connect_handshake(&mut d, "a.b", 80, Some("ann"), Some("pw")).unwrap();
        assert_eq!(&d.output[..4], &[5, 2, 0, 2]);
        let mut want = vec![1u8, 3];
        want.extend_from_slice(b"ann");
        want.push(2);
        want.extend_from_slice(b"pw");
        want.extend_from_slice(&[5, 1, 0, 3, 3]);
        want.extend_from_slice(b"a.b");
        want.extend_from_slice(&[0, 80]);
        assert_eq!(&d.output[4..], &want[..]);
        let mut bad = Duplex::new(&[5, 2, 1, 1]);
        assert!(socks5_connect_handshake(&mut bad, "a.b", 80, Some("ann"), Some("no")).unwrap_err().to_string().contains("login failed"));
    }

    #[test]
    fn socks5_client_errors() {
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0xFF]), "a.b", 1, None, None).unwrap_err().to_string().contains("refused the login"));
        assert!(socks5_connect_handshake(&mut Duplex::new(&[4, 0]), "a.b", 1, None, None).is_err());
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 9]), "a.b", 1, None, None).is_err());
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0, 5, 5, 0, 1]), "a.b", 1, None, None).unwrap_err().to_string().contains("code 5"));
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0, 5, 0, 0, 9]), "a.b", 1, None, None).unwrap_err().to_string().contains("unknown address"));
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0]), "a.b", 1, None, None).is_err(), "truncated answer");
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0]), "ünï.example", 1, None, None).is_err(), "non-ASCII name");
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 0]), &"a".repeat(256), 1, None, None).is_err());
        assert!(socks5_connect_handshake(&mut Duplex::new(&[5, 2, 1, 0]), "a.b", 1, Some(&"u".repeat(256)), None).is_err());
    }

    #[test]
    fn socks5_client_domain_reply_is_skipped_correctly() {
        // reply with a domain-name bound address: 1 length byte + name + 2 port bytes
        let mut d = Duplex::new(&[5, 0, 5, 0, 0, 3, 4, b'a', b'b', b'c', b'd', 0, 1]);
        socks5_connect_handshake(&mut d, "x.y", 1, None, None).unwrap();
        assert_eq!(d.input.position() as usize, d.input.get_ref().len(), "every byte of the reply was consumed");
    }

    #[test]
    fn http_connect_ok_and_exact_request() {
        let mut d = Duplex::new(b"HTTP/1.1 200 Connection established\r\nVia: x\r\n\r\nTUNNEL");
        http_connect_handshake(&mut d, "example.com", 443, None, None).unwrap();
        assert_eq!(String::from_utf8(d.output.clone()).unwrap(), "CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n\r\n");
        assert_eq!(&d.input.get_ref()[d.input.position() as usize..], b"TUNNEL", "tunnel bytes are not consumed");
    }

    #[test]
    fn http_connect_login_and_ipv6() {
        let mut d = Duplex::new(b"HTTP/1.0 200 OK\r\n\r\n");
        http_connect_handshake(&mut d, "[2001:db8::1]", 8443, Some("ann"), Some("pw")).unwrap();
        let sent = String::from_utf8(d.output).unwrap();
        assert!(sent.starts_with("CONNECT [2001:db8::1]:8443 HTTP/1.1\r\nHost: [2001:db8::1]:8443\r\n"));
        assert!(sent.contains("Proxy-Authorization: Basic YW5uOnB3\r\n"), "{}", sent);
    }

    #[test]
    fn http_connect_refusals() {
        for answer in ["HTTP/1.1 403 Forbidden\r\n\r\n", "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n", "garbage\r\n\r\n", "", "HTTP/2 200\r\n\r\n", "HTTP/1.1 2000 x\r\n\r\n"] {
            assert!(http_connect_handshake(&mut Duplex::new(answer.as_bytes()), "a.b", 1, None, None).is_err(), "{:?}", answer);
        }
        assert!(http_connect_handshake(&mut Duplex::new(b""), "a b", 1, None, None).is_err(), "space in host");
        assert!(http_connect_handshake(&mut Duplex::new(b""), "a\r\nX: y", 1, None, None).is_err(), "header injection");
        assert!(http_connect_handshake(&mut Duplex::new(b""), "a.b", 1, Some("u\r\nX: y"), None).is_err());
        assert!(http_connect_handshake(&mut Duplex::new(b""), "a.b", 1, Some("u"), Some("p\nq")).is_err());
    }

    fn browser_request(addr: &[u8], cmd: u8) -> Vec<u8> {
        let mut v = vec![5, 1, 0, 5, cmd, 0];
        v.extend_from_slice(addr);
        v
    }

    #[test]
    fn server_reads_domain_ipv4_ipv6() {
        let mut a = vec![3, 11];
        a.extend_from_slice(b"example.com");
        a.extend_from_slice(&[1, 0xBB]);
        let mut d = Duplex::new(&browser_request(&a, 1));
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Connect { host: "example.com".into(), port: 443 });
        assert_eq!(d.output, vec![5, 0], "greeting answered, no login");
        let mut d = Duplex::new(&browser_request(&[1, 8, 8, 4, 4, 0, 53], 1));
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Connect { host: "8.8.4.4".into(), port: 53 });
        let mut v6 = vec![4];
        v6.extend_from_slice(&[0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]);
        v6.extend_from_slice(&[0, 80]);
        let mut d = Duplex::new(&browser_request(&v6, 1));
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Connect { host: "2001:db8::1".into(), port: 80 });
    }

    #[test]
    fn server_refuses_what_it_cannot_do() {
        let mut d = Duplex::new(&browser_request(&[1, 1, 1, 1, 0, 80], 3));  // UDP ASSOCIATE
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Unsupported);
        let mut want = vec![5u8, 0];
        want.extend_from_slice(&reply(7));
        assert_eq!(d.output, want);
        let mut d = Duplex::new(&browser_request(&[1, 1, 1, 1, 0, 80], 2));  // BIND
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Unsupported);
        let mut d = Duplex::new(&[4, 1, 0]);
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Bad, "not SOCKS5");
        let mut d = Duplex::new(&[5, 1, 2]);
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Bad, "only login offered, we need none");
        assert_eq!(d.output, vec![5, 0xFF]);
        let mut d = Duplex::new(&browser_request(&[9, 1, 1, 1, 1, 0, 80], 1));
        assert_eq!(socks5_server_request(&mut d).unwrap(), Request::Bad, "unknown address type");
        assert!(d.output.ends_with(&reply(8)));
        let mut a = vec![3, 5];
        a.extend_from_slice(b"a b c");
        a.extend_from_slice(&[0, 80]);
        assert_eq!(socks5_server_request(&mut Duplex::new(&browser_request(&a, 1))).unwrap(), Request::Bad, "space in a name");
        assert_eq!(socks5_server_request(&mut Duplex::new(&browser_request(&[3, 0, 0, 80], 1))).unwrap(), Request::Bad, "empty name");
        assert!(socks5_server_request(&mut Duplex::new(&[5, 1])).is_err(), "truncated greeting");
        assert!(socks5_server_request(&mut Duplex::new(&[])).is_err());
    }

    #[test]
    fn replies_have_the_right_shape() {
        assert_eq!(reply(0), [5, 0, 0, 1, 0, 0, 0, 0, 0, 0]);
        assert_eq!(reply(5)[1], 5);
        assert_eq!(reply(2).len(), 10);
    }
}
