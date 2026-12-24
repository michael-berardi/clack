// CL4004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f() { let mut o = Some(String::new()); let mut p = &mut o; match o { Some(ref mut a) => { p = &mut o; a.push('x'); p.is_some(); } None => {} } }
fn main() {}
