// CL4005
fn all(v: &Vec<String>) -> &Vec<String> { v }
fn f() -> Vec<&'static str> { let own = vec!["a".to_string()]; let mut c: Vec<&str> = vec![]; for x in all(&own) { c.push(x.as_str()); } c }
fn main() { println!("{:?}", f()); }
