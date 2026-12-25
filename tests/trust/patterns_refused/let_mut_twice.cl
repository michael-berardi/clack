// CL4004
struct P { a: i64, s: String }
fn f() { let mut p = P { a: 1, s: String::new() }; let P { s, .. } = &mut p; let q = &mut p; q.s.push('x'); s.push('y'); }
fn main() {}
