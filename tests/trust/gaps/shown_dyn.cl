use std::fmt::{self, Debug, Display};
#[derive(Debug, Clone)] struct P { x: i64, name: String }
#[derive(Debug)] enum K { A, B(P) }
struct W(Box<dyn Debug>);
impl Debug for W { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { f.write_str("W:")?; Debug::fmt(&self.0, f) } }
struct R<'a>(&'a dyn Debug);
impl<'a> Display for R<'a> { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { Debug::fmt(self.0, f) } }
fn show(d: &dyn Debug) -> String { format!("<{:?}>", d) }
fn main() {
    let p = P { x: 1, name: "a\"b".to_string() };
    println!("{} {} {} {}", show(&p), show(&K::A), show(&K::B(p.clone())), show(&5));
    println!("{:?} {:?}", W(Box::new(p.clone())), W(Box::new("s".to_string())));
    println!("{}", R(&p));
    let all: Vec<Box<dyn Debug>> = vec![Box::new(p), Box::new(3), Box::new(K::A)];
    println!("{:?}", all);
}
