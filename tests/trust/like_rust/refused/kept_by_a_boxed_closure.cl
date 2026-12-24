// CL4005
#[derive(Debug)] struct O { a: Vec<i64> }
fn pick<'a>(o: &'a O, all: &mut Vec<Box<dyn Fn() -> usize + 'a>>) { all.push(Box::new(move || o.a.len())); }
fn main() { let mut all = vec![]; { let o = O { a: vec![1] }; pick(&o, &mut all); } println!("{}", all[0]()); }
