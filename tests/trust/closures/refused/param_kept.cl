// CL4005
struct Bus { all: Vec<Box<dyn Fn()>> }
fn add(b: &mut Bus, s: &str) { b.all.push(Box::new(move || println!("{}", s))); }
fn main() { let mut b = Bus { all: vec![] }; { let t = String::from("x"); add(&mut b, &t); } for f in &b.all { f(); } }
