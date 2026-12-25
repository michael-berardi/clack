// CL4004
struct P { s: String }
fn main() { let d = P { s: "d".to_string() }; let mut l = vec![&d]; let mut t = &&d; for x in &l { t = x; } l.clear(); println!("{}", t.s); }
