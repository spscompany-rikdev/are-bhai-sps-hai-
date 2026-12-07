//! File integrity helpers: SHA-256 of a file and "does this folder still match its file list" (used by the installer repair check
//! and by the automatic updater to verify the downloaded installer).  Safe Rust only.
use crate::json::esc;
use sha2::{Digest, Sha256};
use std::io::Read;
use std::path::{Component, Path};

fn hex(bytes: &[u8]) -> String {
    const H: &[u8; 16] = b"0123456789abcdef";
    let mut s = String::with_capacity(bytes.len() * 2);
    for b in bytes { s.push(H[(b >> 4) as usize] as char); s.push(H[(b & 15) as usize] as char); }
    s
}

/// Lower-case hex SHA-256 of the file, or None when it cannot be read.
pub fn sha256_file(path: &str) -> Option<String> {
    let mut f = std::fs::File::open(path).ok()?;
    let mut h = Sha256::new();
    let mut buf = vec![0u8; 64 * 1024];
    loop {
        let n = f.read(&mut buf).ok()?;
        if n == 0 { break; }
        h.update(&buf[..n]);
    }
    Some(hex(&h.finalize()))
}

/// A relative path that stays inside the folder (no "..", no drive or root).
fn safe_relative(p: &str) -> bool {
    !p.is_empty() && Path::new(p).components().all(|c| matches!(c, Component::Normal(_)))
}

/// `manifest` lines: `<sha256>  <size>  <relative/path>`.  Returns
/// `{"total":N,"missing":[..],"changed":[..],"missing_count":N,"changed_count":N}` (lists are cut at 40 names).
pub fn verify_manifest(dir: &str, manifest: &str) -> String {
    let (mut total, mut mc, mut cc) = (0usize, 0usize, 0usize);
    let (mut missing, mut changed): (Vec<String>, Vec<String>) = (Vec::new(), Vec::new());
    for line in manifest.lines() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') { continue; }
        // "<sha256>  <size>  <path>": the fields are separated by runs of blanks, the path itself may contain blanks
        let Some((sha, rest)) = line.split_once(char::is_whitespace) else { continue };
        let Some((size, rel)) = rest.trim_start().split_once(char::is_whitespace) else { continue };
        let rel = rel.trim();
        if sha.len() != 64 || !safe_relative(rel) { continue; }
        let Ok(size) = size.parse::<u64>() else { continue };
        total += 1;
        let full = Path::new(dir).join(rel);
        match std::fs::metadata(&full) {
            Err(_) => { mc += 1; if missing.len() < 40 { missing.push(rel.to_string()); } }
            Ok(m) => {
                let same = m.is_file() && m.len() == size && sha256_file(&full.to_string_lossy()).map(|h| h.eq_ignore_ascii_case(sha)).unwrap_or(false);
                if !same { cc += 1; if changed.len() < 40 { changed.push(rel.to_string()); } }
            }
        }
    }
    let list = |v: &Vec<String>| v.iter().map(|s| esc(s)).collect::<Vec<_>>().join(",");
    format!("{{\"total\":{},\"missing_count\":{},\"changed_count\":{},\"missing\":[{}],\"changed\":[{}]}}", total, mc, cc, list(&missing), list(&changed))
}


/// Brings the installed folder `app_dir` up to date with the verified new package folder `new_dir` (Linux and macOS updates, repair):
/// only files that are missing or different are written (each one next to the target first, then renamed over it), files of the old
/// version that the new one no longer has are removed, the `chrome-sandbox` helper is never replaced (it needs special rights).
/// Returns `{"copied":N,"skipped":N,"removed":N,"failed":[..]}`; an error text when the package does not match its own file list.
pub fn apply_update(new_dir: &str, app_dir: &str) -> Result<String, String> {
    let new_root = Path::new(new_dir);
    let app_root = Path::new(app_dir);
    let new_manifest = std::fs::read_to_string(new_root.join("files.manifest")).map_err(|_| "the package has no files.manifest".to_string())?;
    let check = verify_manifest(new_dir, &new_manifest);
    if !check.contains("\"missing_count\":0") || !check.contains("\"changed_count\":0") || check.contains("\"total\":0") {
        return Err(format!("the package does not match its own file list: {check}"));
    }
    let old_manifest = std::fs::read_to_string(app_root.join("files.manifest")).unwrap_or_default();
    let (mut copied, mut skipped, mut removed) = (0usize, 0usize, 0usize);
    let mut failed: Vec<String> = Vec::new();
    let mut wanted: std::collections::HashSet<String> = std::collections::HashSet::new();
    for line in new_manifest.lines() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') { continue; }
        let Some((sha, rest)) = line.split_once(char::is_whitespace) else { continue };
        let Some((_size, rel)) = rest.trim_start().split_once(char::is_whitespace) else { continue };
        let rel = rel.trim();
        if sha.len() != 64 || !safe_relative(rel) { continue; }
        wanted.insert(rel.to_string());
        let src = new_root.join(rel);
        let dst = app_root.join(rel);
        if rel == "chrome-sandbox" && dst.exists() { skipped += 1; continue; }
        let same = std::fs::metadata(&dst).map(|m| m.is_file()).unwrap_or(false)
            && sha256_file(&dst.to_string_lossy()).map(|h| h.eq_ignore_ascii_case(sha)).unwrap_or(false);
        if same { skipped += 1; continue; }
        if let Some(parent) = dst.parent() { let _ = std::fs::create_dir_all(parent); }
        let tmp = dst.with_extension(format!("{}.sps-new", dst.extension().map(|e| e.to_string_lossy().to_string()).unwrap_or_default()));
        let step = std::fs::copy(&src, &tmp).and_then(|_| {
            #[cfg(unix)]
            {
                use std::os::unix::fs::PermissionsExt;
                if let Ok(m) = std::fs::metadata(&src) { std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(m.permissions().mode() & 0o755))?; }
            }
            std::fs::rename(&tmp, &dst)
        });
        match step {
            Ok(_) => copied += 1,
            Err(e) => { let _ = std::fs::remove_file(&tmp); if failed.len() < 20 { failed.push(format!("{rel}: {e}")); } }
        }
    }
    for line in old_manifest.lines() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') { continue; }
        let Some((_sha, rest)) = line.split_once(char::is_whitespace) else { continue };
        let Some((_size, rel)) = rest.trim_start().split_once(char::is_whitespace) else { continue };
        let rel = rel.trim();
        if !safe_relative(rel) || wanted.contains(rel) || rel == "files.manifest" { continue; }
        if std::fs::remove_file(app_root.join(rel)).is_ok() { removed += 1; }
    }
    let _ = std::fs::copy(new_root.join("files.manifest"), app_root.join("files.manifest"));
    let list = failed.iter().map(|s| esc(s)).collect::<Vec<_>>().join(",");
    Ok(format!("{{\"copied\":{copied},\"skipped\":{skipped},\"removed\":{removed},\"failed\":[{list}]}}"))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    fn temp(name: &str) -> std::path::PathBuf {
        let d = std::env::temp_dir().join(format!("sps_fileutil_{}_{}", name, std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn sha_of_known_text() {
        let d = temp("sha");
        let p = d.join("a.txt");
        std::fs::File::create(&p).unwrap().write_all(b"abc").unwrap();
        assert_eq!(sha256_file(&p.to_string_lossy()).unwrap(), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        assert!(sha256_file(&d.join("none").to_string_lossy()).is_none());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn manifest_finds_missing_and_changed() {
        let d = temp("man");
        std::fs::write(d.join("good.dll"), b"abc").unwrap();
        std::fs::write(d.join("bad.dll"), b"abd").unwrap();
        let m = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  3  good.dll\n\
                 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  3  bad.dll\n\
                 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  3  gone.dll\n\
                 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  3  ../evil.dll\n";
        let r = verify_manifest(&d.to_string_lossy(), m);
        assert!(r.contains("\"total\":3"), "{r}");
        assert!(r.contains("\"missing_count\":1") && r.contains("gone.dll"), "{r}");
        assert!(r.contains("\"changed_count\":1") && r.contains("bad.dll"), "{r}");
        assert!(!r.contains("evil"), "{r}");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn apply_update_copies_only_what_differs_and_removes_stale() {
        let newd = temp("apply_new");
        let app = temp("apply_app");
        std::fs::create_dir_all(newd.join("sub")).unwrap();
        std::fs::write(newd.join("same.dll"), b"abc").unwrap();
        std::fs::write(newd.join("diff.dll"), b"NEW").unwrap();
        std::fs::write(newd.join("sub").join("fresh.pak"), b"abc").unwrap();
        std::fs::write(app.join("same.dll"), b"abc").unwrap();
        std::fs::write(app.join("diff.dll"), b"old").unwrap();
        std::fs::write(app.join("stale.dll"), b"gone").unwrap();
        let sha = |p: &std::path::Path| sha256_file(&p.to_string_lossy()).unwrap();
        let line = |rel: &str, p: &std::path::Path| format!("{}  {}  {}\n", sha(p), std::fs::metadata(p).unwrap().len(), rel);
        let nm = line("same.dll", &newd.join("same.dll")) + &line("diff.dll", &newd.join("diff.dll")) + &line("sub/fresh.pak", &newd.join("sub").join("fresh.pak"));
        std::fs::write(newd.join("files.manifest"), &nm).unwrap();
        let om = format!("{}  3  same.dll\n{}  3  stale.dll\n", sha(&app.join("same.dll")), sha(&app.join("stale.dll")));
        std::fs::write(app.join("files.manifest"), om).unwrap();
        let r = apply_update(&newd.to_string_lossy(), &app.to_string_lossy()).unwrap();
        assert!(r.contains("\"copied\":2") && r.contains("\"skipped\":1") && r.contains("\"removed\":1"), "{r}");
        assert_eq!(std::fs::read(app.join("diff.dll")).unwrap(), b"NEW");
        assert!(app.join("sub").join("fresh.pak").exists());
        assert!(!app.join("stale.dll").exists());
        // a package whose file does not match its own list is refused and nothing is touched
        std::fs::write(newd.join("diff.dll"), b"TAMPERED").unwrap();
        std::fs::write(app.join("diff.dll"), b"keep").unwrap();
        assert!(apply_update(&newd.to_string_lossy(), &app.to_string_lossy()).is_err());
        assert_eq!(std::fs::read(app.join("diff.dll")).unwrap(), b"keep");
        let _ = std::fs::remove_dir_all(&newd);
        let _ = std::fs::remove_dir_all(&app);
    }
}
