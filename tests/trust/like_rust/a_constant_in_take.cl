const W: usize = 2;
fn trimmed(l: &[String]) -> &[String] { let end = l.iter().rposition(|r| !r.trim().is_empty()).map_or(0, |i| i + 1); &l[..end] }
struct F { lines: Vec<String> }
fn open(f: &F) -> usize { let rows: Vec<&String> = trimmed(&f.lines).iter().rev().take(W).collect(); for (i, r) in trimmed(&f.lines).iter().rev().take(W).enumerate() { println!("{} {}", i, r); } rows.len() }
fn main() { println!("{}", open(&F { lines: vec!["a".into(), "b".into(), "c".into(), " ".into()] })); }
