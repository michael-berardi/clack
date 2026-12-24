fn e<'a>(o: &[&'a str]) -> Vec<&'a str> { let mut v = Vec::new(); for x in o { v.push(*x); } v }
fn main() { let s = String::from("one two"); let r; { let v = vec![&s[1..]]; r = e(&v); } println!("{:?}", r); }
