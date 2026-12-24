// CL4005
use std::collections::HashMap; use std::sync::Mutex;
struct S<'a> { name: String, map: HashMap<&'a str, i32> }
fn split<'b, 'a>(s: &'b mut S<'a>) -> (&'b str, &'b mut HashMap<&'a str, i32>) { (&s.name, &mut s.map) }
fn main() { let m = Mutex::new(S { name: String::from("a"), map: HashMap::new() }); { let mut g = m.lock().unwrap(); let (x, map) = split(&mut *g); map.entry(x).or_insert(0); } println!("{}", m.lock().unwrap().map.len()); }
