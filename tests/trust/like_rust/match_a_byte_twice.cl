fn m(p: &[u8], t: &[u8]) -> i64 {
    let Some((&first, rest)) = p.split_first() else { return -1; };
    let at = match first { b'(' => Some(0), b'?' | b'*' | b'+' if rest.first() == Some(&b'(') => Some(1), _ => None };
    if let Some(n) = at { return n; }
    match first { b'*' => 10, b'?' | b'(' => 11, b'[' => 12, b'\\' if !rest.is_empty() => 13, byte => if t.first() == Some(&byte) { 14 } else { 15 } }
}
fn main() { println!("{} {} {} {} {} {}", m(b"", b""), m(b"(a", b""), m(b"?(", b""), m(b"*a", b""), m(b"\\a", b""), m(b"q", b"q")); }
