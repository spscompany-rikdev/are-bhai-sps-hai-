//! Server profiles: validation of what the user typed, and clean-up of WireGuard configs (port of `parse_wireguard`).
use crate::json::esc;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Socks5,
    Http,
    Wireguard,
    Tor,
}

impl Kind {
    pub fn parse(s: &str) -> Option<Kind> {
        match s {
            "socks5" => Some(Kind::Socks5),
            "http" => Some(Kind::Http),
            "wireguard" => Some(Kind::Wireguard),
            "tor" => Some(Kind::Tor),
            _ => None,
        }
    }
    pub fn tag(self) -> &'static str {
        match self {
            Kind::Socks5 => "socks5",
            Kind::Http => "http",
            Kind::Wireguard => "wireguard",
            Kind::Tor => "tor",
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Server {
    pub kind: Kind,
    pub name: String,
    pub host: String,
    pub port: u16,
    pub user: Option<String>,
    pub password: Option<String>,
    /// Cleaned WireGuard config (Wireguard only).
    pub conf: String,
    /// "host:port" of the WireGuard peer (Wireguard only).
    pub endpoint: String,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct WgInfo {
    pub clean: String,
    pub endpoint: String,
    pub host: String,
    pub port: u16,
}

/// wg-quick lines that could run programs or change routing tables: never copied into the helper's config.
const FORBIDDEN: [&str; 6] = ["postup", "predown", "postdown", "preup", "table", "saveconfig"];

fn is_wg_key(s: &str) -> bool {
    let b = s.as_bytes();
    b.len() == 44 && b[43] == b'=' && b[..43].iter().all(|c| c.is_ascii_alphanumeric() || *c == b'+' || *c == b'/')
}

fn is_digits(s: &str, min: usize, max: usize) -> bool {
    s.len() >= min && s.len() <= max && s.bytes().all(|c| c.is_ascii_digit())
}

/// `host:port` or `[ipv6]:port`. Returns (host without brackets, port).
fn split_endpoint(ep: &str) -> Option<(String, u16)> {
    let (host, port) = if let Some(rest) = ep.strip_prefix('[') {
        let (inside, tail) = rest.split_once("]:")?;
        if inside.is_empty() || !inside.bytes().all(|c| c.is_ascii_hexdigit() || c == b':') {
            return None;
        }
        (inside.to_string(), tail)
    } else {
        let (h, p) = ep.rsplit_once(':')?;
        if h.is_empty() || h.bytes().any(|c| c.is_ascii_whitespace() || c == b':') {
            return None;
        }
        (h.to_string(), p)
    };
    if !is_digits(port, 1, 5) {
        return None;
    }
    let n: u32 = port.parse().ok()?;
    if n == 0 || n > 65535 {
        return None;
    }
    Some((host, n as u16))
}

/// Validates a wg-quick config and returns the cleaned text plus the peer endpoint. The error texts are meant for the user.
pub fn parse_wireguard(text: &str) -> Result<WgInfo, String> {
    let mut section: Option<String> = None;
    let mut private_key = String::new();
    let mut has_address = false;
    let mut public_key = String::new();
    let mut endpoint = String::new();
    let mut out: Vec<String> = Vec::new();
    for raw in text.lines() {
        let line = raw.split('#').next().unwrap_or("").trim();
        if line.is_empty() {
            continue;
        }
        if line.starts_with('[') {
            let name = line.trim_matches(|c| c == '[' || c == ']').trim().to_lowercase();
            if name != "interface" && name != "peer" {
                return Err(format!("unknown section [{}]", name));
            }
            out.push(if name == "interface" { "[Interface]".to_string() } else { "[Peer]".to_string() });
            section = Some(name);
            continue;
        }
        let sec = match &section {
            Some(s) => s.clone(),
            None => return Err(format!("cannot read the line: {}", line.chars().take(40).collect::<String>())),
        };
        let (k, v) = match line.split_once('=') {
            Some((k, v)) => (k.trim(), v.trim()),
            None => return Err(format!("cannot read the line: {}", line.chars().take(40).collect::<String>())),
        };
        let lk = k.to_lowercase();
        if FORBIDDEN.contains(&lk.as_str()) {
            continue;
        }
        if sec == "interface" {
            if lk == "privatekey" {
                private_key = v.to_string();
            } else if lk == "address" {
                has_address = true;
            }
        } else if lk == "publickey" {
            public_key = v.to_string();
        } else if lk == "endpoint" {
            endpoint = v.to_string();
        }
        out.push(format!("{} = {}", k, v));
    }
    if !is_wg_key(&private_key) {
        return Err("the [Interface] PrivateKey is missing or not valid".to_string());
    }
    if !is_wg_key(&public_key) {
        return Err("the [Peer] PublicKey is missing or not valid".to_string());
    }
    let (host, port) = match split_endpoint(&endpoint) {
        Some(x) => x,
        None => return Err("the [Peer] Endpoint must look like host:port".to_string()),
    };
    if !has_address {
        return Err("the [Interface] Address is missing".to_string());
    }
    Ok(WgInfo { clean: out.join("\n") + "\n", endpoint, host, port })
}

fn has_control(s: &str) -> bool {
    s.chars().any(|c| c.is_control())
}

fn valid_host(h: &str) -> bool {
    !h.is_empty() && h.len() <= 253 && h.bytes().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'.' | b'-' | b'_' | b':' | b'[' | b']'))
}

/// Checks what the user typed for one server and returns the clean profile. `port` is text because it comes from a form.
pub fn check_server(kind: &str, name: &str, host: &str, port: &str, user: &str, password: &str, conf: &str) -> Result<Server, String> {
    let kind = Kind::parse(kind).ok_or_else(|| "unknown server type".to_string())?;
    let name = name.trim().to_string();
    if name.chars().count() > 60 || has_control(&name) {
        return Err("the name is too long or has strange characters (60 characters at most)".to_string());
    }
    match kind {
        Kind::Tor => Ok(Server { kind, name: if name.is_empty() { "Tor (free, anonymous, slower)".to_string() } else { name }, host: String::new(), port: 0, user: None, password: None, conf: String::new(), endpoint: String::new() }),
        Kind::Wireguard => {
            let info = parse_wireguard(conf)?;
            let shown = if name.is_empty() { info.endpoint.clone() } else { name };
            Ok(Server { kind, name: shown, host: info.host, port: info.port, user: None, password: None, conf: info.clean, endpoint: info.endpoint })
        }
        Kind::Socks5 | Kind::Http => {
            let host = host.trim().to_string();
            if !valid_host(&host) {
                return Err("the host must be a name or an IP address (letters, digits, dots and dashes)".to_string());
            }
            let port: u16 = match port.trim().parse::<u32>() {
                Ok(p) if (1..=65535).contains(&p) => p as u16,
                _ => return Err("the port must be a number from 1 to 65535".to_string()),
            };
            let user = user.trim();
            if user.len() > 255 || has_control(user) {
                return Err("the user name is too long or has strange characters".to_string());
            }
            if password.len() > 255 || has_control(password) {
                return Err("the password is too long or has strange characters".to_string());
            }
            if user.is_empty() && !password.is_empty() {
                return Err("a password needs a user name".to_string());
            }
            Ok(Server {
                kind,
                name: if name.is_empty() { host.clone() } else { name },
                host,
                port,
                user: if user.is_empty() { None } else { Some(user.to_string()) },
                password: if password.is_empty() { None } else { Some(password.to_string()) },
                conf: String::new(),
                endpoint: String::new(),
            })
        }
    }
}

/// JSON for the C++ side (it stores the profile): includes the cleaned config and the password, so it must never reach a page.
pub fn check_json(kind: &str, name: &str, host: &str, port: &str, user: &str, password: &str, conf: &str) -> String {
    match check_server(kind, name, host, port, user, password, conf) {
        Ok(s) => format!(
            "{{\"ok\":true,\"kind\":{},\"name\":{},\"host\":{},\"port\":{},\"user\":{},\"password\":{},\"conf\":{},\"endpoint\":{}}}",
            esc(s.kind.tag()),
            esc(&s.name),
            esc(&s.host),
            s.port,
            esc(s.user.as_deref().unwrap_or("")),
            esc(s.password.as_deref().unwrap_or("")),
            esc(&s.conf),
            esc(&s.endpoint)
        ),
        Err(e) => format!("{{\"ok\":false,\"error\":{}}}", esc(&e)),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const K1: &str = "YAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
    const K2: &str = "xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8Dg=";

    fn conf() -> String {
        format!("[Interface]\nPrivateKey = {}\nAddress = 10.0.0.2/32\nDNS = 1.1.1.1\n\n[Peer]\nPublicKey = {}\nEndpoint = vpn.example.com:51820\nAllowedIPs = 0.0.0.0/0\n", K1, K2)
    }

    #[test]
    fn good_config_is_cleaned_and_described() {
        let i = parse_wireguard(&conf()).unwrap();
        assert_eq!(i.endpoint, "vpn.example.com:51820");
        assert_eq!((i.host.as_str(), i.port), ("vpn.example.com", 51820));
        assert!(i.clean.starts_with("[Interface]\nPrivateKey = "));
        assert!(i.clean.contains("[Peer]\nPublicKey = "));
        assert!(i.clean.ends_with('\n'));
    }

    #[test]
    fn script_and_routing_lines_are_dropped() {
        let c = format!("{}\n", conf()).replace("DNS = 1.1.1.1", "DNS = 1.1.1.1\nPostUp = rm -rf /\nPreDown = x\nTable = off\nSaveConfig = true\nPreUp = y\nPostDown = z");
        let i = parse_wireguard(&c).unwrap();
        for bad in ["PostUp", "PreDown", "Table", "SaveConfig", "PreUp", "PostDown", "rm -rf"] {
            assert!(!i.clean.contains(bad), "{} must be dropped", bad);
        }
        assert!(i.clean.contains("DNS = 1.1.1.1"));
    }

    #[test]
    fn comments_blank_lines_and_case_are_handled() {
        let c = format!("# my server\n[interface]  # mine\nprivatekey = {}\naddress = 10.0.0.2/32\n\n[PEER]\nPUBLICKEY={}\nendpoint = [2001:db8::1]:51820 # v6\n", K1, K2);
        let i = parse_wireguard(&c).unwrap();
        assert_eq!((i.host.as_str(), i.port), ("2001:db8::1", 51820));
        assert!(i.clean.starts_with("[Interface]\n"));
    }

    #[test]
    fn broken_configs_say_what_is_wrong() {
        let e = |c: String| parse_wireguard(&c).unwrap_err();
        assert!(e(conf().replace("[Peer]", "[Other]")).contains("unknown section"));
        assert!(e("PrivateKey = x\n".to_string()).contains("cannot read the line"));
        assert!(e("[Interface]\nnonsense\n".to_string()).contains("cannot read the line"));
        assert!(e(conf().replace(K1, "short")).contains("PrivateKey"));
        assert!(e(conf().replace(K2, "short")).contains("PublicKey"));
        assert!(e(conf().replace("Endpoint = vpn.example.com:51820", "Endpoint = nonsense")).contains("Endpoint"));
        assert!(e(conf().replace(":51820", ":99999")).contains("Endpoint"));
        assert!(e(conf().replace(":51820", ":0")).contains("Endpoint"));
        assert!(e(conf().replace("Address = 10.0.0.2/32\n", "")).contains("Address"));
        assert!(e(String::new()).contains("PrivateKey"));
    }

    #[test]
    fn key_shape() {
        assert!(is_wg_key(K1));
        assert!(!is_wg_key(&K1[..43]));
        assert!(!is_wg_key(&format!("{}x", K1)));
        assert!(!is_wg_key(&K1.replace('+', "!")));
        assert!(!is_wg_key(&format!("{}-", &K1[..43])));
    }

    #[test]
    fn endpoint_shapes() {
        assert_eq!(split_endpoint("a.b:1"), Some(("a.b".to_string(), 1)));
        assert_eq!(split_endpoint("[::1]:65535"), Some(("::1".to_string(), 65535)));
        for bad in ["", "a", "a:", ":80", "a b:80", "a:b", "a:123456", "[::1]:", "[]:80", "[zz]:80", "[::1]80", "1:2:3", "a:65536"] {
            assert_eq!(split_endpoint(bad), None, "{:?}", bad);
        }
    }

    #[test]
    fn proxies_are_validated() {
        let s = check_server("socks5", "  Home  ", " 10.0.0.5 ", "1080", " ann ", "p w", "").unwrap();
        assert_eq!((s.kind, s.name.as_str(), s.host.as_str(), s.port), (Kind::Socks5, "Home", "10.0.0.5", 1080));
        assert_eq!((s.user.as_deref(), s.password.as_deref()), (Some("ann"), Some("p w")));
        let s = check_server("http", "", "proxy.example.com", "8080", "", "", "").unwrap();
        assert_eq!((s.name.as_str(), s.user, s.password), ("proxy.example.com", None, None));
        let s = check_server("socks5", "v6", "[::1]", "9050", "", "", "").unwrap();
        assert_eq!(s.host, "[::1]");
        for (h, p, u, pw) in [("", "1080", "", ""), ("a b", "1080", "", ""), ("a;b", "1080", "", ""), ("h", "0", "", ""), ("h", "65536", "", ""), ("h", "x", "", ""), ("h", "", "", ""),
                              ("h", "1", "", "secret"), ("h", "1", "a\r\nb", ""), ("h", "1", "u", "p\nq")] {
            assert!(check_server("socks5", "", h, p, u, pw, "").is_err(), "{:?} {:?} {:?} {:?}", h, p, u, pw);
        }
        assert!(check_server("socks5", "", &"a".repeat(254), "1", "", "", "").is_err());
        assert!(check_server("socks5", "", "h", "1", &"u".repeat(256), "", "").is_err());
        assert!(check_server("socks5", "", "h", "1", "u", &"p".repeat(256), "").is_err());
        assert!(check_server("socks5", &"n".repeat(61), "h", "1", "", "", "").is_err());
        assert!(check_server("socks5", "bad\nname", "h", "1", "", "", "").is_err());
        assert!(check_server("socks4", "", "h", "1", "", "", "").is_err());
    }

    #[test]
    fn tor_and_wireguard_profiles() {
        let t = check_server("tor", "", "", "", "", "", "").unwrap();
        assert_eq!(t.kind, Kind::Tor);
        assert!(t.name.starts_with("Tor"));
        let w = check_server("wireguard", "", "", "", "", "", &conf()).unwrap();
        assert_eq!((w.name.as_str(), w.endpoint.as_str(), w.port), ("vpn.example.com:51820", "vpn.example.com:51820", 51820));
        assert!(check_server("wireguard", "x", "", "", "", "", "junk").is_err());
    }

    #[test]
    fn json_answers() {
        let ok = check_json("socks5", "Home", "h.example", "1080", "ann", "pw", "");
        assert!(ok.starts_with("{\"ok\":true,\"kind\":\"socks5\",\"name\":\"Home\""));
        assert!(ok.contains("\"port\":1080") && ok.contains("\"password\":\"pw\""));
        let bad = check_json("socks5", "", "", "1", "", "", "");
        assert!(bad.starts_with("{\"ok\":false,\"error\":\""));
        let w = check_json("wireguard", "", "", "", "", "", &conf());
        assert!(w.contains("\\n") && w.contains("\"endpoint\":\"vpn.example.com:51820\""));
    }
}
