fn r<'a>(o: &'a Vec<i64>, d: &'a i64, c: bool) -> &'a i64 { (|| { if c { return &o[0]; } d })() }
fn f<'a>(o: &'a String, d: &'a String) -> &'a String { [o].iter().fold(d, |_, x| *x) }
fn main() { println!("{} {}", r(&vec![4], &3, true), f(&"a".to_string(), &"b".to_string())); }
