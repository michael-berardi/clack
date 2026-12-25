struct P { s: String }
fn back<'a>(o: &'a Vec<&'a P>) -> &'a P { o.iter().cloned().next().unwrap() }
fn back2<'a>(o: &'a Vec<&'a P>) -> &'a P { o.last().copied().unwrap() }
fn back3<'a>(o: &Vec<&'a P>) -> &'a P { let mut z = o[0]; for x in o.iter() { z = *x; } z }
fn main() { let a = P { s: "a".to_string() }; let o = vec![&a, &a]; println!("{} {} {}", back(&o).s, back2(&o).s, back3(&o).s); }
