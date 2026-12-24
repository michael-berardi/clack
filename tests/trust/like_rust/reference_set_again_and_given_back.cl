fn pick<'a>(a: &'a [i64], v: &'a Vec<Vec<i64>>, n: usize) -> &'a [i64] { let mut q = a; for x in v { if x.len() > n { q = x; } } q }
fn rest(v: &Vec<i64>) -> &[i64] { let mut q = &v[..]; while q.len() > 1 { q = &q[1..]; } q }
fn arm(v: &Vec<Vec<i64>>, b: bool) -> &Vec<i64> { let mut q = if b { &v[0] } else { &v[1] }; if q.is_empty() { q = &v[1]; } q }
fn sl(v: &Vec<i64>, b: bool) -> &[i64] { let mut q = if b { &v[1..] } else { v }; if b { q = &q[1..]; } q }
fn main() { let v = vec![vec![1, 2, 3], vec![4]]; println!("{:?} {:?} {:?} {:?} {:?} {:?}", pick(&[7], &v, 2), pick(&[7], &v, 5), rest(&v[0]), arm(&v, true), sl(&v[0], true), sl(&v[0], false));
 let mut w = v.clone(); { let mut q = &w[0]; if q.len() == 3 { q = &w[1]; } println!("{:?}", q); } w[0].push(1); println!("{:?}", w); }
