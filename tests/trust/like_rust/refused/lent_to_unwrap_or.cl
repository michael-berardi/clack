// CL4004
fn show(x: &String) { println!("{:?}", x); }
fn main() { let o = format!("abcdefghijklmnopqrstuvwxyz{}", 1); let r = None.unwrap_or(&o); drop(o); show(r); }
