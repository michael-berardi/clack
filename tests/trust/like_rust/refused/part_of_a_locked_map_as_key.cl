// CL4005
use std::collections::HashMap; use std::sync::Mutex;
struct S<'a> { x: i32, map: HashMap<&'a mut i32, i32> }
fn split<'b, 'a>(s: &'b mut S<'a>) -> (&'b mut i32, &'b mut HashMap<&'a mut i32, i32>) { (&mut s.x, &mut s.map) }
fn main() { let m = Mutex::new(S { x: 1, map: HashMap::new() }); { let mut g = m.lock().unwrap(); let (x, map) = split(&mut *g); map.entry(x).or_insert(0); } println!("{}", m.lock().unwrap().map.len()); }
