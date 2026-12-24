fn spans(s: &str) -> Vec<&str> {
    let seps: Vec<usize> = s.match_indices(['/', ':']).map(|(i, _)| i).collect(); let starts = std::iter::once(0).chain(seps.iter().map(|i| i + 1)); let mut out = Vec::new();
    for start in starts { out.push(&s[start..]); out.extend(seps.iter().filter(|&&e| e >= start).map(|&e| &s[start..e])); } out
}
fn main() { println!("{:?}", spans("a/bc:d")); }
