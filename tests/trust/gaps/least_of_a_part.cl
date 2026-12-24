// Rust: b b b. Clack: d d b: over a part of a slice parameter (`s[1..].iter()`) `min_by` gives the last one it looked at, not the
// smallest; `s.iter().skip(1)` is right. Cloning what it found can also read freed memory, producing corrupted text that failed JSON serialization
fn part(s: &[(String, f64)]) -> String { s[1..].iter().min_by(|a, b| a.1.total_cmp(&b.1)).unwrap().0.clone() }
fn kept(s: &[(String, f64)]) -> String { s[1..].iter().filter(|t| t.1 > 0.0).min_by(|a, b| a.1.total_cmp(&b.1)).unwrap().0.clone() }
fn skip(s: &[(String, f64)]) -> String { s.iter().skip(1).min_by(|a, b| a.1.total_cmp(&b.1)).unwrap().0.clone() }
fn main() {
    let s: Vec<(String, f64)> = vec![("a".into(), 5.0), ("b".into(), 1.0), ("c".into(), 2.0), ("d".into(), 3.0)];
    println!("{} {} {}", part(&s), kept(&s), skip(&s));
}
