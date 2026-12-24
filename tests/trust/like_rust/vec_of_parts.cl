fn split(p: &str) -> Option<(&str, Vec<&str>, &str)> {
    let (mut start, mut alt, mut i) = (0usize, Vec::new(), 0usize); let b = p.as_bytes();
    while i < b.len() { if b[i] == b',' { alt.push(&p[start..i]); if alt.len() == 1 && alt[0].contains("..") { alt[0] = "*"; } start = i + 1; } if b[i] == b'}' { alt.push(&p[start..i]); return Some((&p[..1], alt, &p[i + 1..])); } i += 1; }
    None
}
fn scopes(v: &str) -> Vec<&str> { let mut s = Vec::new(); let mut start = 0; for (i, c) in v.char_indices() { if c == ',' { s.push(&v[start..i]); start = i + 1; } } if start == 0 { return v.split(' ').filter(|x| !x.is_empty()).collect(); } s.push(&v[start..]); s.retain(|x| !x.is_empty()); s }
fn main() { println!("{:?} {:?} {:?} {:?}", split("a..b,c}rest"), split("x"), scopes("a,,b"), scopes("k l  m")); }
