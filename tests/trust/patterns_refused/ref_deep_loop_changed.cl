// CL4004
struct P { a: i64, s: String }
fn f() { let mut v: Vec<Vec<String>> = vec![vec![String::new()]]; let mut kept: Vec<&String> = Vec::new(); for w in &v { for s in w { kept.push(s); } } v.clear(); println!("{:?}", kept); }
fn main() {}
