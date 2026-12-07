//! Built-in content scan for downloaded files. It looks at a sample from the start of the file and (for zip archives) the
//! directory at its end. It finds known test strings, hacking-tool names, commands that cripple recovery, programs hidden
//! behind a document name and dangerous archive entries. It is a heuristic, not a replacement for an antivirus engine.
use crate::json::esc;

const EICAR: &[u8] = b"X5O!P%@AP[4\\PZX54(P^)7CC)7}$EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*";

const DOC_EXT: &[&str] = &["jpg", "jpeg", "png", "gif", "webp", "bmp", "svg", "ico", "mp3", "wav", "ogg", "mp4", "webm", "mkv", "avi", "mov", "pdf", "txt", "csv", "json", "xml", "md", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "rtf"];
const PROGRAM_EXT: &[&str] = &["exe", "scr", "bat", "cmd", "com", "pif", "msi", "vbs", "vbe", "js", "jse", "wsf", "hta", "ps1", "lnk", "jar", "dll", "reg", "sh", "appimage", "apk"];

fn ext_of(name: &str) -> String {
    let n = name.rsplit(['/', '\\']).next().unwrap_or(name);
    match n.rfind('.') { Some(i) if i + 1 < n.len() => n[i + 1..].to_ascii_lowercase(), _ => String::new() }
}

fn find(hay: &[u8], needle: &[u8], from: usize) -> Option<usize> {
    if needle.is_empty() || hay.len() < needle.len() || from > hay.len() - needle.len() { return None; }
    hay[from..].windows(needle.len()).position(|w| w == needle).map(|p| p + from)
}
fn lower(b: &[u8]) -> Vec<u8> { b.iter().map(|c| c.to_ascii_lowercase()).collect() }
fn has(low: &[u8], s: &str) -> bool { find(low, s.as_bytes(), 0).is_some() }

/// "a<ws>b" with at least one whitespace byte between the words.
fn has_cmd(low: &[u8], a: &str, b: &str) -> bool {
    let mut from = 0;
    while let Some(i) = find(low, a.as_bytes(), from) {
        let mut j = i + a.len();
        let start = j;
        while j < low.len() && (low[j] == b' ' || low[j] == b'\t') { j += 1; }
        if j > start && low[j..].starts_with(b.as_bytes()) { return true; }
        from = i + 1;
    }
    false
}

fn encoded_powershell(low: &[u8]) -> bool {
    let mut from = 0;
    while let Some(i) = find(low, b"powershell", from) {
        let end = (i + 10 + 120).min(low.len());
        let win = &low[i..end];
        if let Some(k) = find(win, b" -enc", 0).or_else(|| find(win, b" -encodedcommand", 0)) {
            // a long base64 run after the switch
            let mut run = 0;
            for &c in &win[k..] {
                if c.is_ascii_alphanumeric() || c == b'+' || c == b'/' || c == b'=' { run += 1; if run >= 40 { return true; } } else { run = 0; }
            }
        }
        from = i + 1;
    }
    false
}

fn disguised(name_ext: &str, head: &[u8]) -> Option<&'static str> {
    if !DOC_EXT.contains(&name_ext) { return None; }
    if head.starts_with(b"MZ") && head.len() > 64 { return Some("a Windows program"); }
    if head.starts_with(&[0x7f, b'E', b'L', b'F']) { return Some("a Linux program"); }
    if head.starts_with(&[0xcf, 0xfa, 0xed, 0xfe]) || head.starts_with(&[0xce, 0xfa, 0xed, 0xfe]) || head.starts_with(&[0xca, 0xfe, 0xba, 0xbe]) { return Some("a macOS program"); }
    if head.starts_with(b"#!") && name_ext != "txt" && name_ext != "md" && name_ext != "csv" && name_ext != "json" && name_ext != "xml" && name_ext != "svg" { return Some("a script"); }
    None
}

fn u16le(b: &[u8], i: usize) -> usize { b[i] as usize | (b[i + 1] as usize) << 8 }
fn u32le(b: &[u8], i: usize) -> u64 { b[i] as u64 | (b[i + 1] as u64) << 8 | (b[i + 2] as u64) << 16 | (b[i + 3] as u64) << 24 }

/// Reads the zip central directory out of the tail of the file. Returns (entry names, compressed total, uncompressed total).
pub fn zip_entries(tail: &[u8]) -> Option<(Vec<String>, u64, u64)> {
    if tail.len() < 22 { return None; }
    let mut eocd = None;
    let mut i = tail.len() - 22;
    loop {
        if tail[i..].starts_with(&[0x50, 0x4b, 0x05, 0x06]) { eocd = Some(i); break; }
        if i == 0 || tail.len() - i > 65_557 { break; }
        i -= 1;
    }
    let e = eocd?;
    let count = u16le(tail, e + 10);
    let size = u32le(tail, e + 12) as usize;
    if size > e { // directory begins before our sample: read what we have from the start of the sample
        return Some((Vec::new(), 0, 0));
    }
    let mut p = e - size;
    let (mut names, mut comp, mut unc) = (Vec::new(), 0u64, 0u64);
    for _ in 0..count.min(20_000) {
        if p + 46 > tail.len() || !tail[p..].starts_with(&[0x50, 0x4b, 0x01, 0x02]) { break; }
        let (c, u) = (u32le(tail, p + 20), u32le(tail, p + 24));
        let (n, x, m) = (u16le(tail, p + 28), u16le(tail, p + 30), u16le(tail, p + 32));
        if p + 46 + n > tail.len() { break; }
        names.push(String::from_utf8_lossy(&tail[p + 46..p + 46 + n]).into_owned());
        comp = comp.saturating_add(c);
        unc = unc.saturating_add(u);
        p += 46 + n + x + m;
    }
    Some((names, comp, unc))
}

/// `head` = first bytes of the file (the sample), `tail` = last bytes (for archives), `deep` = also scan the whole sample for patterns,
/// `archives` = look inside zip archives. Returns {"threat":[..],"warn":[..]}.
pub fn scan_json(name: &str, head: &[u8], tail: &[u8], deep: bool, archives: bool) -> String {
    let mut threat: Vec<String> = Vec::new();
    let mut warn: Vec<String> = Vec::new();
    let ext = ext_of(name);
    if let Some(what) = disguised(&ext, head) { threat.push(format!("The file is named .{} but it is {}.", ext, what)); }
    if deep {
        let low = lower(head);
        if find(head, EICAR, 0).is_some() { threat.push("Antivirus test string (EICAR).".into()); }
        if encoded_powershell(&low) { threat.push("Encoded PowerShell command.".into()); }
        if has_cmd(&low, "vssadmin", "delete") && has(&low, "shadows") || has_cmd(&low, "wmic", "shadowcopy") && has(&low, "delete") || has_cmd(&low, "bcdedit", "/set") { threat.push("Command that disables system recovery.".into()); }
        if has(&low, "mimikatz") || has(&low, "sekurlsa") || has(&low, "lsadump") || has(&low, "kerberos::golden") { threat.push("Credential-dumping tool signature.".into()); }
        if has_cmd(&low, "certutil", "-decode") || has_cmd(&low, "certutil", "-urlcache") || has_cmd(&low, "certutil", "-split") || has_cmd(&low, "bitsadmin", "/transfer") || has_cmd(&low, "bitsadmin", "/download") { warn.push("Uses a system tool to download or decode files.".into()); }
        let inj = ["createremotethread", "writeprocessmemory", "virtualallocex", "reflectiveloader"].iter().filter(|s| has(&low, s)).count();
        if inj >= 2 { threat.push("Process-injection behaviour.".into()); }
    }
    if archives && (ext == "zip" || ext == "jar" || head.starts_with(&[0x50, 0x4b, 0x03, 0x04])) {
        if let Some((names, comp, unc)) = zip_entries(tail) {
            if comp > 0 && unc / comp.max(1) > 1000 && unc > 1 << 30 { threat.push("Archive expands to a huge size (zip bomb).".into()); }
            let mut shown = 0;
            for n in &names {
                let low = n.to_ascii_lowercase();
                if low.starts_with('/') || low.starts_with('\\') || low.contains("../") || low.contains("..\\") || (low.len() > 1 && low.as_bytes()[1] == b':') {
                    threat.push(format!("Archive entry escapes its folder: {}", n.chars().take(80).collect::<String>()));
                    break;
                }
                let e = ext_of(&low);
                if PROGRAM_EXT.contains(&e.as_str()) && ext != "jar" && shown < 3 { warn.push(format!("Archive contains a program: {}", n.chars().take(80).collect::<String>())); shown += 1; }
            }
        }
    }
    let l = |v: &Vec<String>| v.iter().map(|s| esc(s)).collect::<Vec<_>>().join(",");
    format!("{{\"threat\":[{}],\"warn\":[{}]}}", l(&threat), l(&warn))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn eicar_is_a_threat() {
        let mut f = b"hello ".to_vec();
        f.extend_from_slice(EICAR);
        assert!(scan_json("a.txt", &f, &[], true, false).contains("EICAR"));
    }
    #[test]
    fn plain_text_is_clean() {
        assert_eq!(scan_json("a.txt", b"just some notes", &[], true, true), "{\"threat\":[],\"warn\":[]}");
    }
    #[test]
    fn program_behind_picture_name() {
        let mut f = b"MZ".to_vec();
        f.extend(std::iter::repeat(0u8).take(100));
        assert!(scan_json("holiday.jpg", &f, &[], false, false).contains("Windows program"));
        assert!(!scan_json("setup.exe", &f, &[], false, false).contains("named"));
    }
    #[test]
    fn credential_tool_and_encoded_powershell() {
        assert!(scan_json("x.bin", b"...MiMiKatz...", &[], true, false).contains("Credential"));
        let ps = format!("powershell.exe -NoP -enc {}", "A".repeat(60));
        assert!(scan_json("x.bin", ps.as_bytes(), &[], true, false).contains("PowerShell"));
        assert!(!scan_json("x.bin", b"powershell is a shell", &[], true, false).contains("PowerShell"));
    }
    #[test]
    fn deep_off_skips_patterns() {
        assert_eq!(scan_json("x.bin", b"mimikatz", &[], false, false), "{\"threat\":[],\"warn\":[]}");
    }
    fn zip_with(names: &[&str]) -> Vec<u8> {
        let mut cd = Vec::new();
        for n in names {
            cd.extend_from_slice(&[0x50, 0x4b, 0x01, 0x02]);
            cd.extend_from_slice(&[0u8; 16]);
            cd.extend_from_slice(&10u32.to_le_bytes());
            cd.extend_from_slice(&10u32.to_le_bytes());
            cd.extend_from_slice(&(n.len() as u16).to_le_bytes());
            cd.extend_from_slice(&[0u8; 16]);
            cd.extend_from_slice(n.as_bytes());
        }
        let mut z = cd.clone();
        z.extend_from_slice(&[0x50, 0x4b, 0x05, 0x06, 0, 0, 0, 0]);
        z.extend_from_slice(&(names.len() as u16).to_le_bytes());
        z.extend_from_slice(&(names.len() as u16).to_le_bytes());
        z.extend_from_slice(&(cd.len() as u32).to_le_bytes());
        z.extend_from_slice(&0u32.to_le_bytes());
        z.extend_from_slice(&0u16.to_le_bytes());
        z
    }
    #[test]
    fn zip_directory_is_read() {
        let z = zip_with(&["readme.txt", "setup.exe"]);
        let (n, c, u) = zip_entries(&z).unwrap();
        assert_eq!(n, vec!["readme.txt", "setup.exe"]);
        assert_eq!((c, u), (20, 20));
        assert!(scan_json("a.zip", b"PK\x03\x04", &z, false, true).contains("contains a program: setup.exe"));
    }
    #[test]
    fn zip_path_escape_is_a_threat() {
        let z = zip_with(&["../../evil.txt"]);
        assert!(scan_json("a.zip", b"PK\x03\x04", &z, false, true).contains("escapes"));
    }
    #[test]
    fn archive_scan_can_be_off() {
        let z = zip_with(&["setup.exe"]);
        assert_eq!(scan_json("a.zip", b"PK\x03\x04", &z, false, false), "{\"threat\":[],\"warn\":[]}");
    }
}
