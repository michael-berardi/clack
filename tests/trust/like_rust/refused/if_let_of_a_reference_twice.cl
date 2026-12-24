// CL4005
fn show(x: &String) { println!("{}", x); }
fn bs<'a>(o: &'a String, z: &'a String, c: bool) -> &'a String { let mut r = z; if c { r = if let Some(x) = Some(&o) { x } else { z }; } r }
fn main() { let d = format!("d{}", 1); let r; { let o = format!("abcdefghijklmnopqrstuvwxyz{}", 1); r = bs(&o, &d, true); } show(r); }
