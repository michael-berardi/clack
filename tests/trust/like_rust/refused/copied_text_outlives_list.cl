// CL4005
fn show(x: &String) { println!("{:?}", x); }
fn main() { let r; { let o: Vec<String> = vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1)]; r = Some(&o.get(0).unwrap()).copied().unwrap(); } show(r); }
