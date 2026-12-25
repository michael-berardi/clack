use std::path::PathBuf;
fn main() { let p = PathBuf::from("/a/b.c/d"); println!("{:?}", p.components().next_back().map(|part| part.as_os_str().to_os_string())); for c in p.components() { let o = c.as_os_str().to_os_string(); println!("{:?} {}", o, o.len()); } }
