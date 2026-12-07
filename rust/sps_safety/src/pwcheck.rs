//! Password checkup, strength estimate and generator (safe Rust, no network).
//!
//! * Leak check: only the first 5 hex characters of the SHA-1 of a password may leave the computer (HaveIBeenPwned k-anonymity range API).
//!   C++ does the HTTPS request; this module makes the prefix, and compares the answer with the rest of the hash locally.
//! * Local checkup: reused and weak passwords.
//! * Strength estimate: entropy in bits with penalties for common passwords, repeats, sequences and keyboard walks.
//! * Generator: characters or word passphrase, uniform random choice from the operating system random source.
use crate::json::esc;

/// JSON string content without the surrounding quotes.
fn q(s: &str) -> String {
    let e = esc(s);
    e[1..e.len() - 1].to_string()
}

pub const COMMON: &[&str] = &[
    "123456", "1234567", "12345678", "123456789", "1234567890", "password", "password1", "passw0rd", "qwerty", "qwerty123", "abc123", "111111", "000000",
    "iloveyou", "admin", "welcome", "letmein", "monkey", "dragon", "football", "login", "princess", "sunshine", "master", "hello", "freedom", "whatever",
    "trustno1", "654321", "123123", "1q2w3e4r", "qazwsx", "zaq12wsx", "password123", "admin123", "qwertyuiop", "baseball", "superman", "michael", "shadow",
    "abcd1234", "12345", "1234", "000000", "pass", "test", "guest", "root", "changeme", "default",
];

// ---------------------------------------------------------------- SHA-1 (only used to build the k-anonymity request) ----------------------------------------------------------------
pub fn sha1(data: &[u8]) -> [u8; 20] {
    let mut h: [u32; 5] = [0x6745_2301, 0xEFCD_AB89, 0x98BA_DCFE, 0x1032_5476, 0xC3D2_E1F0];
    let mut msg = data.to_vec();
    msg.push(0x80);
    while msg.len() % 64 != 56 {
        msg.push(0);
    }
    msg.extend_from_slice(&((data.len() as u64) * 8).to_be_bytes());
    for chunk in msg.chunks(64) {
        let mut w = [0u32; 80];
        for (i, b) in chunk.chunks(4).enumerate() {
            w[i] = u32::from_be_bytes([b[0], b[1], b[2], b[3]]);
        }
        for i in 16..80 {
            w[i] = (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]).rotate_left(1);
        }
        let (mut a, mut b, mut c, mut d, mut e) = (h[0], h[1], h[2], h[3], h[4]);
        for (i, wi) in w.iter().enumerate() {
            let (f, k) = match i {
                0..=19 => ((b & c) | (!b & d), 0x5A82_7999),
                20..=39 => (b ^ c ^ d, 0x6ED9_EBA1),
                40..=59 => ((b & c) | (b & d) | (c & d), 0x8F1B_BCDC),
                _ => (b ^ c ^ d, 0xCA62_C1D6u32),
            };
            let t = a.rotate_left(5).wrapping_add(f).wrapping_add(e).wrapping_add(k).wrapping_add(*wi);
            e = d;
            d = c;
            c = b.rotate_left(30);
            b = a;
            a = t;
        }
        h[0] = h[0].wrapping_add(a);
        h[1] = h[1].wrapping_add(b);
        h[2] = h[2].wrapping_add(c);
        h[3] = h[3].wrapping_add(d);
        h[4] = h[4].wrapping_add(e);
    }
    let mut out = [0u8; 20];
    for (i, v) in h.iter().enumerate() {
        out[i * 4..i * 4 + 4].copy_from_slice(&v.to_be_bytes());
    }
    out
}

pub fn sha1_hex_upper(s: &str) -> String {
    sha1(s.as_bytes()).iter().map(|b| format!("{:02X}", b)).collect()
}

/// (first 5 characters, remaining 35 characters) of the upper-case SHA-1 of the password.
pub fn range_parts(pw: &str) -> (String, String) {
    let h = sha1_hex_upper(pw);
    (h[..5].to_string(), h[5..].to_string())
}

/// How many leaks contain this password, given the text the range service returned for its prefix (lines "SUFFIX:COUNT").
/// Padding lines (count 0) do not count.
pub fn count_in_range(body: &str, suffix: &str) -> u64 {
    for line in body.lines() {
        let line = line.trim();
        if let Some((a, n)) = line.split_once(':') {
            if a.eq_ignore_ascii_case(suffix) {
                return n.trim().parse::<u64>().unwrap_or(1);
            }
        }
    }
    0
}

// ---------------------------------------------------------------- weakness and strength ----------------------------------------------------------------
fn is_common(pw: &str) -> bool {
    let low = pw.to_lowercase();
    COMMON.contains(&low.as_str())
}

const WALKS: &[&str] = &["qwertyuiop", "asdfghjkl", "zxcvbnm", "1234567890", "qazwsxedc", "1q2w3e4r5t"];

fn has_sequence(pw: &str, min: usize) -> bool {
    let c: Vec<char> = pw.to_lowercase().chars().collect();
    if c.len() < min {
        return false;
    }
    let mut run_up = 1;
    let mut run_down = 1;
    for i in 1..c.len() {
        let d = c[i] as i64 - c[i - 1] as i64;
        run_up = if d == 1 { run_up + 1 } else { 1 };
        run_down = if d == -1 { run_down + 1 } else { 1 };
        if run_up >= min || run_down >= min {
            return true;
        }
    }
    false
}

fn has_walk(pw: &str, min: usize) -> bool {
    let low = pw.to_lowercase();
    let chars: Vec<char> = low.chars().collect();
    if chars.len() < min {
        return false;
    }
    for w in WALKS {
        let rev: String = w.chars().rev().collect();
        for i in 0..=chars.len() - min {
            let part: String = chars[i..i + min].iter().collect();
            if w.contains(&part) || rev.contains(&part) {
                return true;
            }
        }
    }
    false
}

/// Reason text when the password is weak, else "".
pub fn weakness(pw: &str) -> &'static str {
    if pw.is_empty() {
        return "empty";
    }
    if is_common(pw) {
        return "one of the most common passwords";
    }
    let n = pw.chars().count();
    if n < 8 {
        return "shorter than 8 characters";
    }
    let mut uniq: Vec<char> = pw.chars().collect();
    uniq.sort_unstable();
    uniq.dedup();
    if uniq.len() <= 3 {
        return "uses almost the same character everywhere";
    }
    if pw.chars().all(|c| c.is_ascii_digit()) {
        return "only digits";
    }
    if pw.chars().all(|c| c.is_ascii_alphabetic()) && n < 12 {
        return "only letters and short";
    }
    if has_walk(pw, 6) {
        return "follows a keyboard pattern";
    }
    if has_sequence(pw, 6) {
        return "is a simple sequence";
    }
    ""
}

fn pool_size(pw: &str) -> f64 {
    let mut pool = 0.0;
    if pw.chars().any(|c| c.is_ascii_lowercase()) {
        pool += 26.0;
    }
    if pw.chars().any(|c| c.is_ascii_uppercase()) {
        pool += 26.0;
    }
    if pw.chars().any(|c| c.is_ascii_digit()) {
        pool += 10.0;
    }
    if pw.chars().any(|c| c.is_ascii() && !c.is_ascii_alphanumeric()) {
        pool += 33.0;
    }
    if !pw.is_ascii() {
        pool += 100.0;
    }
    pool
}

/// Entropy estimate in bits (a cautious upper bound for a random-looking password, reduced for patterns).
pub fn entropy_bits(pw: &str) -> f64 {
    if pw.is_empty() || is_common(pw) {
        return 0.0;
    }
    let n = pw.chars().count() as f64;
    let mut bits = n * pool_size(pw).max(2.0).log2();
    let mut uniq: Vec<char> = pw.chars().collect();
    uniq.sort_unstable();
    uniq.dedup();
    // repeated characters add little: count distinct characters fully and the rest at a quarter
    let dup = n - uniq.len() as f64;
    bits -= dup * pool_size(pw).max(2.0).log2() * 0.75;
    if has_walk(pw, 4) {
        bits *= 0.6;
    }
    if has_sequence(pw, 4) {
        bits *= 0.7;
    }
    bits.max(0.0)
}

/// {"bits":n,"score":0..4,"label":"...","tips":["..."]}
pub fn strength_json(pw: &str) -> String {
    let bits = entropy_bits(pw);
    let (score, label) = match bits {
        b if b < 28.0 => (0, "Very weak"),
        b if b < 40.0 => (1, "Weak"),
        b if b < 60.0 => (2, "Fair"),
        b if b < 80.0 => (3, "Strong"),
        _ => (4, "Very strong"),
    };
    let mut tips: Vec<&str> = Vec::new();
    let w = weakness(pw);
    if !w.is_empty() {
        tips.push(w);
    }
    if pw.chars().count() < 12 {
        tips.push("use at least 12 characters");
    }
    if !pw.is_empty() && pool_size(pw) < 62.0 {
        tips.push("mix upper-case, lower-case letters and digits");
    }
    tips.push("use a different password on every site");
    let t: Vec<String> = tips.iter().map(|s| format!("\"{}\"", q(s))).collect();
    format!("{{\"bits\":{:.1},\"score\":{},\"label\":\"{}\",\"tips\":[{}]}}", bits, score, label, t.join(","))
}

// ---------------------------------------------------------------- local checkup (reused + weak) ----------------------------------------------------------------
pub struct Entry {
    pub id: String,
    pub site: String,
    pub user: String,
    pub pw: String,
}

fn unescape(s: &str) -> String {
    let mut o = String::with_capacity(s.len());
    let mut it = s.chars();
    while let Some(c) = it.next() {
        if c == '\\' {
            match it.next() {
                Some('t') => o.push('\t'),
                Some('n') => o.push('\n'),
                Some('r') => o.push('\r'),
                Some('\\') => o.push('\\'),
                Some(x) => {
                    o.push('\\');
                    o.push(x)
                }
                None => o.push('\\'),
            }
        } else {
            o.push(c);
        }
    }
    o
}

/// One entry per line: id TAB site TAB user TAB password, with backslash, tab and line breaks escaped as \\ \t \n \r.
pub fn parse_entries(text: &str) -> Vec<Entry> {
    text.lines()
        .filter_map(|l| {
            let mut p = l.split('\t');
            let (id, site, user, pw) = (p.next()?, p.next()?, p.next()?, p.next()?);
            Some(Entry { id: unescape(id), site: unescape(site), user: unescape(user), pw: unescape(pw) })
        })
        .collect()
}

fn issue(kind: &str, e: &Entry, why: &str) -> String {
    format!("{{\"kind\":\"{}\",\"id\":\"{}\",\"site\":\"{}\",\"user\":\"{}\",\"why\":\"{}\"}}", kind, q(&e.id), q(&e.site), q(&e.user), q(why))
}

/// JSON array of reused and weak passwords. Passwords themselves never appear in the answer.
pub fn local_issues_json(text: &str) -> String {
    let entries = parse_entries(text);
    let mut out: Vec<String> = Vec::new();
    let mut count: std::collections::HashMap<&str, usize> = std::collections::HashMap::new();
    for e in &entries {
        if !e.pw.is_empty() {
            *count.entry(e.pw.as_str()).or_insert(0) += 1;
        }
    }
    for e in &entries {
        if let Some(&n) = count.get(e.pw.as_str()) {
            if n > 1 {
                out.push(issue("reused", e, &format!("Same password on {} saved logins", n)));
            }
        }
    }
    for e in &entries {
        let w = weakness(&e.pw);
        if !w.is_empty() {
            out.push(issue("weak", e, &format!("Weak: {}", w)));
        }
    }
    format!("[{}]", out.join(","))
}

/// The leaked issue for one entry (C++ calls it after the range answer matched), same shape as the local ones.
pub fn leaked_issue_json(id: &str, site: &str, user: &str, count: u64) -> String {
    let e = Entry { id: id.into(), site: site.into(), user: user.into(), pw: String::new() };
    let mut digits = count.to_string();
    let mut grouped = String::new();
    while digits.len() > 3 {
        let tail = digits.split_off(digits.len() - 3);
        grouped = format!(",{}{}", tail, grouped);
    }
    issue("leaked", &e, &format!("Found in {}{} known data leaks - change it now", digits, grouped))
}

// ---------------------------------------------------------------- generator ----------------------------------------------------------------
pub const F_UPPER: u32 = 1;
pub const F_LOWER: u32 = 2;
pub const F_DIGITS: u32 = 4;
pub const F_SYMBOLS: u32 = 8;
pub const F_NO_AMBIGUOUS: u32 = 16;
pub const F_CAPITALIZE: u32 = 32;
pub const F_ADD_NUMBER: u32 = 64;

const UPPER: &str = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const LOWER: &str = "abcdefghijklmnopqrstuvwxyz";
const DIGITS: &str = "0123456789";
const SYMBOLS: &str = "!@#$%^&*-_=+?.,:;~";
const AMBIGUOUS: &str = "0O1lI|`'\"";

pub const WORDS: [&str; 256] = [
    "able", "acid", "acorn", "actor", "adapt", "agent", "alarm", "album",
    "alert", "alley", "amber", "angle", "ankle", "apple", "apron", "arena",
    "armor", "arrow", "atlas", "attic", "audio", "autumn", "badge", "bagel",
    "baker", "banjo", "barn", "basil", "beach", "beard", "berry", "bike",
    "bison", "blade", "blank", "blaze", "blend", "bloom", "boat", "bonus",
    "boots", "brave", "bread", "brick", "bridge", "brook", "broom", "brush",
    "cabin", "cable", "camel", "candy", "canoe", "canyon", "cargo", "carrot",
    "castle", "cedar", "chair", "chalk", "charm", "chess", "chief", "cider",
    "cinema", "circle", "clay", "cliff", "clock", "cloud", "clover", "coast",
    "cobra", "cocoa", "coral", "cotton", "couch", "crane", "crayon", "creek",
    "crown", "cube", "curve", "daisy", "dance", "delta", "denim", "desert",
    "diary", "dingo", "dock", "dolphin", "donkey", "dragon", "dream", "drift",
    "drum", "eagle", "earth", "echo", "elbow", "ember", "engine", "fabric",
    "falcon", "fancy", "farm", "feather", "fern", "ferry", "field", "finch",
    "flame", "flute", "forest", "fossil", "fox", "frost", "fudge", "galaxy",
    "garden", "garlic", "gecko", "giant", "ginger", "glacier", "globe", "glove",
    "goat", "gold", "grape", "grass", "gravel", "guitar", "hammer", "harbor",
    "hawk", "hazel", "heart", "hedge", "helmet", "herb", "hill", "honey",
    "horse", "hotel", "igloo", "island", "ivory", "jacket", "jade", "jelly",
    "jewel", "jungle", "kayak", "kernel", "kettle", "kiwi", "koala", "ladder",
    "lagoon", "lake", "lamp", "lantern", "lemon", "lilac", "linen", "lion",
    "lizard", "lotus", "lunar", "magnet", "mango", "maple", "marble", "meadow",
    "melon", "mint", "mirror", "monkey", "moon", "moss", "motor", "mount",
    "mouse", "nectar", "needle", "nest", "noble", "north", "novel", "oasis",
    "ocean", "olive", "onion", "opal", "orbit", "orchid", "otter", "oxygen",
    "paddle", "panda", "paper", "parrot", "peach", "pearl", "pebble", "pepper",
    "piano", "pilot", "pine", "planet", "plum", "polar", "pond", "poppy",
    "puzzle", "quartz", "queen", "quill", "rabbit", "radar", "rain", "raven",
    "reef", "ribbon", "river", "robin", "rocket", "rose", "saddle", "safari",
    "sage", "sailor", "salmon", "sand", "scarf", "shadow", "shell", "shore",
    "silver", "sketch", "slate", "snow", "solar", "spark", "spice", "spoon",
    "squid", "star", "stone", "storm", "sugar", "summit", "swan", "tiger",
];

fn rand_u32() -> Option<u32> {
    let mut b = [0u8; 4];
    getrandom::getrandom(&mut b).ok()?;
    Some(u32::from_le_bytes(b))
}

/// Uniform number in 0..n (rejection sampling: no modulo bias).
fn rand_below(n: u32) -> Option<u32> {
    if n == 0 {
        return None;
    }
    let zone = u32::MAX - (u32::MAX % n + 1) % n;
    loop {
        let x = rand_u32()?;
        if x <= zone {
            return Some(x % n);
        }
    }
}

fn pick(set: &[char]) -> Option<char> {
    Some(set[rand_below(set.len() as u32)? as usize])
}

/// Characters mode. Returns None when no class is selected, the length is outside 4..=128 or the system random source fails.
pub fn generate_chars(length: usize, flags: u32) -> Option<String> {
    if !(4..=128).contains(&length) {
        return None;
    }
    let clean = |s: &str| -> Vec<char> { s.chars().filter(|c| flags & F_NO_AMBIGUOUS == 0 || !AMBIGUOUS.contains(*c)).collect() };
    let mut classes: Vec<Vec<char>> = Vec::new();
    for (bit, set) in [(F_UPPER, UPPER), (F_LOWER, LOWER), (F_DIGITS, DIGITS), (F_SYMBOLS, SYMBOLS)] {
        if flags & bit != 0 {
            let v = clean(set);
            if !v.is_empty() {
                classes.push(v);
            }
        }
    }
    if classes.is_empty() || length < classes.len() {
        return None;
    }
    let all: Vec<char> = classes.iter().flatten().copied().collect();
    let mut out: Vec<char> = Vec::with_capacity(length);
    for c in &classes {
        out.push(pick(c)?); // every chosen class appears at least once
    }
    while out.len() < length {
        out.push(pick(&all)?);
    }
    for i in (1..out.len()).rev() {
        let j = rand_below(i as u32 + 1)? as usize;
        out.swap(i, j);
    }
    Some(out.into_iter().collect())
}

/// Passphrase mode: 3..=12 random words from a 256-word list (8 bits each), optional capitalised words and a two-digit number.
pub fn generate_words(count: usize, flags: u32, sep: &str) -> Option<String> {
    if !(3..=12).contains(&count) || sep.chars().count() > 3 {
        return None;
    }
    let mut parts: Vec<String> = Vec::new();
    for _ in 0..count {
        let w = WORDS[rand_below(256)? as usize];
        if flags & F_CAPITALIZE != 0 {
            let mut c = w.chars();
            let f = c.next()?;
            parts.push(format!("{}{}", f.to_ascii_uppercase(), c.as_str()));
        } else {
            parts.push(w.to_string());
        }
    }
    let mut s = parts.join(sep);
    if flags & F_ADD_NUMBER != 0 {
        s.push_str(sep);
        s.push_str(&format!("{:02}", rand_below(100)?));
    }
    Some(s)
}

/// {"ok":true,"password":"...","bits":n} or {"ok":false,"error":"..."}.  mode: 0 = characters, 1 = words (length = number of words).
pub fn generate_json(mode: i32, length: usize, flags: u32, sep: &str) -> String {
    let (pw, bits) = if mode == 1 {
        let b = length as f64 * 8.0 + if flags & F_ADD_NUMBER != 0 { 100f64.log2() } else { 0.0 };
        (generate_words(length, flags, sep), b)
    } else {
        let g = generate_chars(length, flags);
        let b = g.as_deref().map(entropy_bits).unwrap_or(0.0);
        (g, b)
    };
    match pw {
        Some(p) => format!("{{\"ok\":true,\"password\":\"{}\",\"bits\":{:.1}}}", q(&p), bits),
        None => "{\"ok\":false,\"error\":\"bad_options\"}".to_string(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sha1_vectors() {
        assert_eq!(sha1_hex_upper(""), "DA39A3EE5E6B4B0D3255BFEF95601890AFD80709");
        assert_eq!(sha1_hex_upper("abc"), "A9993E364706816ABA3E25717850C26C9CD0D89D");
        assert_eq!(sha1_hex_upper("password"), "5BAA61E4C9B93F3F0682250B6CF8331B7EE68FD8");
        let million = "a".repeat(1_000_000);
        assert_eq!(sha1_hex_upper(&million), "34AA973CD4C4DAA4F61EEB2BDBAD27316534016F");
        assert_eq!(sha1_hex_upper("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), "84983E441C3BD26EBAAE4AA1F95129E5E54670F1");
    }

    #[test]
    fn range_matching() {
        let (pre, suf) = range_parts("password");
        assert_eq!(pre, "5BAA6");
        assert_eq!(suf, "1E4C9B93F3F0682250B6CF8331B7EE68FD8");
        let body = format!("0018A45C4D1DEF81644B54AB7F969B88D65:3\r\n{}:9545824\r\nFFFF0000FFFF0000FFFF0000FFFF0000FFF:0\r\n", suf);
        assert_eq!(count_in_range(&body, &suf), 9545824);
        assert_eq!(count_in_range(&body, &suf.to_lowercase()), 9545824);
        assert_eq!(count_in_range(&body, "FFFF0000FFFF0000FFFF0000FFFF0000FFF"), 0);
        assert_eq!(count_in_range("", &suf), 0);
        assert_eq!(count_in_range("garbage line\n", &suf), 0);
    }

    #[test]
    fn weak_rules() {
        assert_eq!(weakness(""), "empty");
        assert_eq!(weakness("PASSWORD"), "one of the most common passwords");
        assert_eq!(weakness("abc12"), "shorter than 8 characters");
        assert_eq!(weakness("aaaaaaaaaaaa"), "uses almost the same character everywhere");
        assert_eq!(weakness("12345678901"), "only digits");
        assert_eq!(weakness("abcdefghij"), "only letters and short");
        assert_eq!(weakness("zxcvbnm,./9Q"), "follows a keyboard pattern");
        assert_eq!(weakness("Tr0ub4dor&3xyz"), "");
        assert_eq!(weakness("correct horse battery staple"), "");
        assert_eq!(weakness("k7#Qm2$Lp9!w"), "");
    }

    #[test]
    fn strength_levels() {
        assert_eq!(serde_free::probe(&strength_json("password")).score, 0);
        assert_eq!(serde_free::probe(&strength_json("k7#Qm2$Lp9!wXz4&")).score, 4);
        assert!(serde_free::probe(&strength_json("Tr0ub4dor&3")).score >= 2);
        assert!(entropy_bits("aaaaaaaaaaaaaaaa") < 30.0);
        assert!(entropy_bits("qwertyuiop") < entropy_bits("xkqzvhwpot"));
    }

    /// Tiny reader for the two numbers the tests need (the crate has no JSON parser and the output is flat).
    mod serde_free {
        pub struct Probe {
            pub score: i32,
        }
        pub fn probe(j: &str) -> Probe {
            let i = j.find("\"score\":").unwrap() + 8;
            let n: String = j[i..].chars().take_while(|c| c.is_ascii_digit()).collect();
            Probe { score: n.parse().unwrap() }
        }
    }

    #[test]
    fn local_issues() {
        let text = "0\tsite-a.com\tann\tSame-pw-1234!\n1\tsite-b.com\tann\tSame-pw-1234!\n2\tc.com\tbob\t123456\n3\td.com\tcy\tvK2#9mQ!xT7pLw\n4\te.com\tdi\ta\\tb\\\\c-long-pw-9X\n";
        let j = local_issues_json(text);
        assert_eq!(j.matches("\"kind\":\"reused\"").count(), 2);
        assert_eq!(j.matches("\"kind\":\"weak\"").count(), 1);
        assert!(j.contains("\"site\":\"c.com\""));
        assert!(!j.contains("Same-pw-1234"), "a password must never appear in the answer");
        assert!(!j.contains("vK2#9mQ"));
        assert_eq!(local_issues_json(""), "[]");
        let e = parse_entries(text);
        assert_eq!(e[4].pw, "a\tb\\c-long-pw-9X");
        assert_eq!(parse_entries("only\ttwo\n").len(), 0);
    }

    #[test]
    fn leaked_text() {
        assert!(leaked_issue_json("3", "x.com", "u", 9545824).contains("9,545,824"));
        assert!(leaked_issue_json("3", "x.com", "u", 12).contains("Found in 12 known"));
        assert!(leaked_issue_json("3", "a\"b", "u", 1).contains("a\\\"b"));
    }

    #[test]
    fn generator_chars() {
        for _ in 0..50 {
            let p = generate_chars(16, F_UPPER | F_LOWER | F_DIGITS | F_SYMBOLS).unwrap();
            assert_eq!(p.chars().count(), 16);
            assert!(p.chars().any(|c| c.is_ascii_uppercase()) && p.chars().any(|c| c.is_ascii_lowercase()));
            assert!(p.chars().any(|c| c.is_ascii_digit()) && p.chars().any(|c| SYMBOLS.contains(c)));
        }
        let p = generate_chars(64, F_UPPER | F_LOWER | F_DIGITS | F_NO_AMBIGUOUS).unwrap();
        assert!(!p.chars().any(|c| AMBIGUOUS.contains(c)));
        assert!(generate_chars(16, 0).is_none());
        assert!(generate_chars(3, F_LOWER).is_none());
        assert!(generate_chars(129, F_LOWER).is_none());
        assert!(generate_chars(3, F_LOWER | F_UPPER | F_DIGITS | F_SYMBOLS).is_none());
        assert_ne!(generate_chars(32, F_LOWER).unwrap(), generate_chars(32, F_LOWER).unwrap());
    }

    #[test]
    fn generator_words() {
        let p = generate_words(5, F_CAPITALIZE | F_ADD_NUMBER, "-").unwrap();
        let parts: Vec<&str> = p.split('-').collect();
        assert_eq!(parts.len(), 6);
        assert!(parts[..5].iter().all(|w| w.chars().next().unwrap().is_ascii_uppercase() && WORDS.contains(&w.to_lowercase().as_str())));
        assert!(parts[5].len() == 2 && parts[5].chars().all(|c| c.is_ascii_digit()));
        assert!(generate_words(2, 0, "-").is_none());
        assert!(generate_words(13, 0, "-").is_none());
        assert!(generate_words(4, 0, "toolong").is_none());
        let mut w: Vec<&str> = WORDS.to_vec();
        w.sort_unstable();
        w.dedup();
        assert_eq!(w.len(), 256, "the word list must have 256 different words");
        assert!(WORDS.iter().all(|x| x.chars().all(|c| c.is_ascii_lowercase()) && (3..=8).contains(&x.len())));
    }

    #[test]
    fn generator_json_and_uniform() {
        let j = generate_json(0, 20, F_LOWER | F_DIGITS, "");
        assert!(j.starts_with("{\"ok\":true,\"password\":\""));
        assert_eq!(generate_json(0, 20, 0, ""), "{\"ok\":false,\"error\":\"bad_options\"}");
        assert!(generate_json(1, 6, F_ADD_NUMBER, "-").contains("\"bits\":54.6"));
        let mut seen = [0u32; 7];
        for _ in 0..7000 {
            seen[rand_below(7).unwrap() as usize] += 1;
        }
        assert!(seen.iter().all(|&n| n > 800 && n < 1200), "{:?}", seen);
        assert!(rand_below(0).is_none());
    }
}
