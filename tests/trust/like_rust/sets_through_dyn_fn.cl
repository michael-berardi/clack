use std::collections::*; fn d(s: &mut BTreeSet<i32>, f: &dyn Fn(i32) -> bool) { s.retain(|x| f(*x)); } fn main() { let mut s = BTreeSet::from([1, 2, 3]); d(&mut s, &|x| x > 1); println!("{:?}", s); }
