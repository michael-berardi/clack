fn v(s: &str) -> Option<(u32, u32)> {
    let mut w = s.split_whitespace(); let ver = w.next()?; let mut parts = ver.split('.');
    let major = parts.next().filter(|p| !p.is_empty() && p.chars().all(|c| c.is_ascii_digit()))?; let minor = parts.next();
    if parts.next().is_some() || minor.is_some_and(|m| m.is_empty() || !m.chars().all(|c| c.is_ascii_digit())) { return None; }
    Some((major.parse().ok()?, minor.map_or(Some(0), |m| m.parse().ok())?))
}
fn main() { println!("{:?} {:?} {:?} {:?} {:?}", v("1.2 x"), v("3"), v("1.2.3"), v("a.b"), v("1.")); }
