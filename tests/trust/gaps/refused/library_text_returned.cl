// CL4005
fn part() -> &'static str { let a = std::env::current_dir().unwrap(); let b = a.as_str(); if b.len() > 3 { &b[..3] } else { b } }
fn main() { println!("{}", part()); }
