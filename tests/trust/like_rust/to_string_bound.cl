use std::fmt;
struct P(i32);
impl fmt::Display for P { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { write!(f, "p{}", self.0) } }
fn show<T: ToString>(t: T) -> String { t.to_string() }
fn all<T>(v: &[T]) -> Vec<String> where T: ToString { v.iter().map(|x| x.to_string()).collect() }
fn any(t: impl ToString) -> usize { t.to_string().len() }
fn lent(t: &dyn ToString) -> String { t.to_string() }
struct Line { parts: Vec<String> }
impl Line { fn add(mut self, p: impl ToString) -> Self { self.parts.push(p.to_string()); self } }
fn main() {
    println!("{} {} {} {}", show(5), show("a"), show(P(2)), show(String::from("s")));
    println!("{:?} {} {}", all(&[1, 2]), any('c'), lent(&P(7)));
    println!("{}", Line { parts: vec![] }.add(1).add("two").add(P(3)).parts.join(" "));
}
