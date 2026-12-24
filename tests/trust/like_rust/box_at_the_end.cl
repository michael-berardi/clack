fn t(b: &Box<String>, c: bool) -> &String { if c { b } else { b } } fn main() { println!("{}", t(&Box::new("a".to_string()), true)); }
