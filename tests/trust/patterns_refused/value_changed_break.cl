// CL4004
struct P { a: i64, s: String }
fn f() { let mut v = vec![vec![1]]; let r = 'a: { for w in &v { for n in w { if *n == 1 { break 'a n; } } } &v[0][0] }; v.clear(); println!("{}", r); }
fn main() {}
