fn rows(text: &str) -> usize { let mut n = 0; for l in text.lines() { let (k, r) = l.split_once(':').unwrap_or((l, "")); n += k.len() + r.len(); } n }
fn main() { println!("{}", rows("a:b\nc")); }
