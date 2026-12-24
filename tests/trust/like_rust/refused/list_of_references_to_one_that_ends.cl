// CL4005
struct P { s: String }
fn a(d: &P) -> &P { let q = P { s: format!("{}", 1) }; let l = vec![d, &q]; let mut t = d; for x in &l { t = *x; } t }
fn main() { println!("{}", a(&P { s: "d".to_string() }).s); }
