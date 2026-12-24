// CL4004
fn all(v: &Vec<String>) -> &Vec<String> { v }
fn main() { let mut own = vec!["a".to_string()]; let mut c: Vec<&str> = vec![]; for x in all(&own) { c.push(x.as_str()); } own.push("b".to_string()); println!("{:?}", c); }
