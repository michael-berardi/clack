// CL6001
fn keep<'a>(l: &mut Vec<&'a &'a i64>, x: &'a &'a i64) { l.push(x); }
fn main() { let v = vec![1i64, 2]; let mut l: Vec<&&i64> = vec![]; for n in v.iter() { keep(&mut l, &n); } println!("{}", l[0]); }
