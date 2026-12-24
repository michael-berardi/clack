// `sort` of references to references to texts, and of the like
fn s1() { let t = vec!["b", "a"]; let mut l: Vec<&&str> = t.iter().collect(); l.sort(); println!("{:?}", l); }
fn s2() { let t = vec![2, 1]; let mut l: Vec<&i32> = t.iter().collect(); l.sort(); println!("{:?}", l); }
fn s3() { let t = vec!["b".to_string(), "a".to_string()]; let mut l: Vec<&String> = t.iter().collect(); l.sort(); println!("{:?}", l); }
fn s4() { let t = vec![(2, 1), (1, 3)]; let mut l: Vec<&(i32, i32)> = t.iter().collect(); l.sort(); println!("{:?}", l); }
fn s5() { let t = vec!["b", "a"]; let mut l: Vec<&&str> = t.iter().collect(); l.sort_unstable(); println!("{:?}", l); }
fn s6() { let t = vec!["b", "a"]; let mut l: Vec<&&str> = t.iter().collect(); l.sort_by(|a, b| a.cmp(b)); println!("{:?}", l); }
fn s7() { let t = vec!["b", "a"]; let mut l: Vec<&&str> = t.iter().collect(); l.sort_by_key(|a| a.len()); println!("{:?}", l); }
fn s8() { let t = vec!["b", "a"]; let l: Vec<&&str> = t.iter().collect(); println!("{:?} {:?}", l.iter().max(), l.iter().min()); }
fn s9() { let t = vec!["b", "a", "b"]; let mut l: Vec<&&str> = t.iter().collect(); l.dedup(); println!("{:?} {}", l, l.contains(&&"a")); }
fn s10() { let t = vec![2, 1]; let u: Vec<&i32> = t.iter().collect(); let mut l: Vec<&&i32> = u.iter().collect(); l.sort(); println!("{:?}", l); }
fn main() { s1(); s2(); s3(); s4(); s5(); s6(); s7(); s8(); s9(); s10(); }
