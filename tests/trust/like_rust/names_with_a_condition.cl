struct Loud(i32);
impl Drop for Loud { fn drop(&mut self) { println!("end {}", self.0); } }
fn label(id: &str) -> String { id.to_string() }
fn status(id: &str, or: Option<String>) -> String { match label(id) { l if l != id => l, _ => or.unwrap_or_else(|| id.to_string()) } }
fn pick(v: Vec<i32>) -> Vec<i32> { match v { a if a.len() > 3 => a, b if b.is_empty() => vec![9], c => { let mut c = c; c.push(1); c } } }
fn which(x: Loud) -> i32 { match x { a if a.0 > 5 => { println!("large"); a.0 } b if b.0 > 2 => { println!("middle"); b.0 } _ => { println!("small"); 0 } } }
fn made(n: i32) -> Loud { match Loud(n) { a if a.0 > 5 => a, _ => Loud(100) } }
fn main() {
    println!("{} {}", status("a", None), status("b", Some("c".into())));
    println!("{:?} {:?} {:?}", pick(vec![1, 2, 3, 4]), pick(vec![]), pick(vec![5]));
    println!("{} {} {}", which(Loud(7)), which(Loud(3)), which(Loud(1)));
    println!("{} {}", made(1).0, made(8).0);
    let s = String::from("xy");
    let n = match s { t if t.starts_with('y') => t.len(), t => t.len() + 10 };
    println!("{n}");
}
