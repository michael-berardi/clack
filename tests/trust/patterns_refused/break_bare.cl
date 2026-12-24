// CL3003
struct P { a: i64, s: String }
fn f() { let mut i = 0; let r = loop { i += 1; if i == 1 { break; } if i == 2 { break 5; } }; }
fn main() {}
