//! Download guard: decide, from the file name alone, whether to warn or block. Local only.
#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum Verdict { Allow, Warn, Block }
impl Verdict { pub fn as_str(&self) -> &'static str { match self { Verdict::Allow => "allow", Verdict::Warn => "warn", Verdict::Block => "block" } } }

const PROGRAM: &[&str] = &["exe", "msi", "bat", "cmd", "com", "scr", "pif", "ps1", "psm1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "hta", "jar", "lnk", "reg", "dll", "cpl", "msp", "appx", "msix", "iso", "img", "vhd", "dmg", "pkg", "apk", "sh", "run", "deb", "rpm", "chm"];
const DOCUMENT: &[&str] = &["pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "jpg", "jpeg", "png", "gif", "mp3", "mp4", "zip", "rtf", "csv"];
const MACRO: &[&str] = &["docm", "xlsm", "pptm", "xlam", "dotm"];

pub fn check_filename(name: &str) -> (Verdict, String) {
    let n: String = name.chars().filter(|c| !c.is_control() && *c != '\u{202e}' && *c != '\u{200f}').collect();
    let flipped = n.len() != name.len() || name.contains('\u{202e}');
    let n = n.trim().trim_end_matches(['.', ' ']).to_lowercase();
    let parts: Vec<&str> = n.split('.').collect();
    let ext = if parts.len() > 1 { *parts.last().unwrap() } else { "" };
    if flipped && name.contains('\u{202e}') {
        return (Verdict::Block, "The name uses a hidden right-to-left character to fake its file type.".into());
    }
    if parts.len() >= 3 && PROGRAM.contains(&ext) && DOCUMENT.contains(&parts[parts.len() - 2]) {
        return (Verdict::Block, format!("Double extension (.{}.{}): this is a program pretending to be a document.", parts[parts.len() - 2], ext));
    }
    if PROGRAM.contains(&ext) { return (Verdict::Warn, format!("A .{} file can run code on your computer. Keep it only if you trust the source.", ext)); }
    if MACRO.contains(&ext) { return (Verdict::Warn, format!("A .{} file may contain macros that run code.", ext)); }
    (Verdict::Allow, String::new())
}
