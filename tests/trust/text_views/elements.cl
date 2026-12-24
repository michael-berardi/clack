struct H<'a> { s: &'a str }
fn main() { let n = String::from("abc"); let r; { let v = vec![H { s: &n }]; let mut x = ""; for q in &v { x = q.s; } r = x; } println!("{}", r); }
