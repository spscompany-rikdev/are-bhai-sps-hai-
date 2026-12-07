use std::io::BufRead;
fn main() { for l in std::io::stdin().lock().lines() { let l = l.unwrap(); let r = sps_safety::page_check(&l); println!("{}\t{}\t{}", r.level.as_str(), r.financial, r.lines.join(" | ")); } }
