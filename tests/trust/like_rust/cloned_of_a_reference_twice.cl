struct P { s: String }
fn back(o: &Vec<P>) -> &P { Some(&&o[1]).cloned().unwrap() }
fn main() { let o = vec![P { s: "a".to_string() }, P { s: "b".to_string() }]; println!("{}", back(&o).s); }
