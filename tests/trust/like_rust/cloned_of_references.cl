#[derive(Clone, Debug)] struct P { s: String }
fn f<'a>(o: &'a Vec<&'a P>) -> Vec<&'a P> { o.iter().cloned().filter(|p| p.s != "x").collect() }
fn g(o: &Vec<P>) -> Vec<P> { o.iter().cloned().collect() }
fn h(o: Option<&P>) -> P { o.cloned().unwrap() }
fn i<'a>(o: Option<&&'a P>) -> &'a P { o.cloned().unwrap() }
fn main() { let a = P { s: "a".to_string() }; let o = vec![&a, &a]; println!("{:?} {:?} {:?} {:?}", f(&o), g(&vec![a.clone()]), h(Some(&a)), i(o.first())); let l: Vec<&str> = vec!["q", "r"]; let k: Vec<&str> = l.iter().cloned().collect(); println!("{:?} {:?}", k, l.last().cloned()); }
