// CL4005
fn main() { let mut all: Vec<Box<dyn Fn() -> usize>> = Vec::new(); { let s = String::from("abc"); all.push(Box::new(|| s.len())); } println!("{}", all[0]()); }
