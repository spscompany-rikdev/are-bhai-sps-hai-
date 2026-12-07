//! Support-form link validation.
//! Only a Google Forms link may appear on the support page, and only `docs.google.com/forms` may be put inside a frame.
//! A mistyped or tampered `support_form.txt` therefore can never show another website inside our support page.

const ALLOWED_PREFIXES: [&str; 3] = [
    "https://docs.google.com/forms/",
    "https://forms.gle/",
    "https://forms.google.com/",
];

/// Returns the trimmed link when it is an allowed Google Forms link, otherwise an empty string.
pub fn form_url(candidate: &str) -> String {
    let c = candidate.trim();
    if c.is_empty() || c.len() > 2048 { return String::new(); }
    if c.chars().any(|ch| ch.is_control() || ch.is_whitespace() || matches!(ch, '"' | '\'' | '<' | '>' | '\\' | '`')) { return String::new(); }
    if ALLOWED_PREFIXES.iter().any(|p| c.starts_with(*p) && c.len() > p.len()) { c.to_string() } else { String::new() }
}

/// `viewform?embedded=true` is the Google-supported way to show a form inside a page.
/// Short `forms.gle` links cannot be framed, so they return an empty string (the page then offers an "open in a new tab" button).
pub fn embed_url(form: &str) -> String {
    let f = form_url(form);
    if !f.starts_with("https://docs.google.com/forms/") { return String::new(); }
    let no_fragment = f.split('#').next().unwrap_or("");
    let base = no_fragment.split('?').next().unwrap_or("");
    let base = match base.strip_suffix("/edit") { Some(b) => format!("{}/viewform", b), None => base.to_string() };
    format!("{}?embedded=true", base)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accepts_only_google_forms() {
        assert_eq!(form_url("  https://forms.gle/AbC123  "), "https://forms.gle/AbC123");
        assert_eq!(form_url("https://docs.google.com/forms/d/e/1FAIpQ/viewform"), "https://docs.google.com/forms/d/e/1FAIpQ/viewform");
        assert_eq!(form_url("https://forms.google.com/x"), "https://forms.google.com/x");
        for bad in ["", "   ", "http://forms.gle/x", "https://forms.gle/", "https://evil.example/forms/x",
                    "https://docs.google.com.evil.example/forms/x", "https://docs.google.com/document/d/1",
                    "javascript:alert(1)", "https://forms.gle/x y", "https://forms.gle/x\"onload=1", "https://forms.gle/<x>"] {
            assert_eq!(form_url(bad), "", "must reject {:?}", bad);
        }
        assert_eq!(form_url(&format!("https://forms.gle/{}", "a".repeat(2100))), "");
    }

    #[test]
    fn embed_only_for_docs_forms() {
        assert_eq!(embed_url("https://docs.google.com/forms/d/e/1FAIpQ/viewform?usp=sf_link"), "https://docs.google.com/forms/d/e/1FAIpQ/viewform?embedded=true");
        assert_eq!(embed_url("https://docs.google.com/forms/d/1FAIpQ/edit"), "https://docs.google.com/forms/d/1FAIpQ/viewform?embedded=true");
        assert_eq!(embed_url("https://docs.google.com/forms/d/1FAIpQ/viewform#responses"), "https://docs.google.com/forms/d/1FAIpQ/viewform?embedded=true");
        assert_eq!(embed_url("https://forms.gle/AbC123"), "");
        assert_eq!(embed_url("https://evil.example/forms/x"), "");
        assert_eq!(embed_url(""), "");
    }
}
