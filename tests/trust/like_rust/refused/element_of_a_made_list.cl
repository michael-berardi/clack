// CL4005
fn make() -> Vec<String> { vec!["a".to_string()] }
fn f() -> usize { let mut c: Vec<&str> = vec![]; { let own = make(); for x in own.iter() { c.push(x.as_str()); } } c.len() }
fn main() { println!("{}", f()); }
