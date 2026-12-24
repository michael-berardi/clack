// `insert`, `replace` and `get_or_insert` of an option.
mod j1 {
pub fn main() { let s = "abc".to_string(); let mut t: Option<&str> = None; t.insert(&s[1..]); println!("{:?}", t); }
}
mod j2 {
pub fn main() { let s = "abc".to_string(); let mut t: Option<&str> = None; t.replace(&s); println!("{:?}", t); }
}
mod j3 {
pub fn main() { let mut t: Option<String> = None; t.insert("a".to_string()).push('b'); println!("{:?}", t); *t.get_or_insert(String::new()) += "x"; println!("{:?}", t); }
}
mod j4 {
pub fn main() { let mut t: Option<i64> = None; t.insert(3); println!("{:?}", t); let r = t.insert(4); *r += 1; println!("{:?}", t); }
}
mod j5 {
pub fn main() { let s = "abc".to_string(); let mut t: Option<&str> = Some("q"); let o = t.replace(&s[1..]); println!("{:?} {:?}", t, o); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { j1::main(); j2::main(); j3::main(); j4::main(); j5::main(); }
