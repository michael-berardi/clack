#[derive(Clone, Debug)] struct P { s: String }
fn f<'a>(o: &'a Vec<&'a P>) -> Vec<&'a P> { o.iter().cloned().filter(|p| p.s != "x").collect() }
fn main() { let a = P { s: "a".to_string() }; println!("{:?}", f(&vec![&a, &a])); }
