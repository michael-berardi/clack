use std::collections::BTreeSet; fn bs() -> usize { let mut s = BTreeSet::from([1, 2]); let t = s.take(&1); s.replace(2); println!("{:?} {:?}", t, s.get(&2)); s.len() }
fn trimmed(l: &[String]) -> &[String] { let end = l.iter().rposition(|r| !r.trim().is_empty()).map_or(0, |i| i + 1); &l[..end] }
struct F { lines: Vec<String> }
fn open(f: &F) -> usize { let rows: Vec<&String> = trimmed(&f.lines).iter().rev().take(2).collect(); for (i, r) in trimmed(&f.lines).iter().rev().take(3).enumerate() { println!("{} {}", i, r); } rows.len() }
fn main() { println!("{}", bs()); println!("{}", open(&F { lines: vec!["a".into(), "b".into(), "c".into(), " ".into()] })); }
