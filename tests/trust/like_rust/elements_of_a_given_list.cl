struct T { s: String, n: Vec<i64> }
fn all(v: &Vec<T>) -> &Vec<T> { v }
fn some(v: &Vec<T>) -> Option<&Vec<T>> { if v.is_empty() { None } else { Some(v) } }
fn part(v: &[T]) -> &[T] { &v[1..] }
fn a(v: &Vec<T>) -> Vec<&str> { let mut c = vec![]; for x in all(v) { if x.n.is_empty() { c.push("-"); continue; } c.push(x.s.as_str()); } c }
fn b(v: &Vec<T>) -> Option<Vec<&T>> { let mut c = vec![]; for x in some(v)?.iter() { c.push(x); } Some(c) }
fn c(v: &Vec<T>) -> Vec<&i64> { let mut c = vec![]; let l = all(v); for x in l { for y in &x.n { c.push(y); } } c }
fn d(v: &Vec<T>) -> Vec<(usize, &String)> { let mut c = vec![]; for (i, x) in part(v).iter().enumerate() { c.push((i, &x.s)); } c }
fn main() {
    let v = vec![T { s: "first text".into(), n: vec![1, 2] }, T { s: "second text".into(), n: vec![] }, T { s: "third text".into(), n: vec![3] }];
    println!("{:?} {:?} {:?}", a(&v), b(&v).map(|l| l.iter().map(|t| t.s.len()).collect::<Vec<_>>()), b(&vec![]).is_none()); println!("{:?} {:?}", c(&v), d(&v));
}
