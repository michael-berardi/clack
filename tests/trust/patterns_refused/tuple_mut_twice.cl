// CL4004
struct P { a: i64, s: String }
fn f() { let mut a = Some(String::new()); match (&mut a, &mut a) { (Some(x), Some(y)) => { x.push('x'); y.push('y'); } _ => {} } }
fn main() {}
