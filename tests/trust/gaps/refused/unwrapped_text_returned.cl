// CL4005
fn some() -> Option<String> { Some("abcd".to_string()) }
fn part() -> &'static str { let s = some().expect("some"); let l = s.as_str(); if l.len() > 3 { &l[..3] } else { l } }
fn main() { println!("{}", part()); }
