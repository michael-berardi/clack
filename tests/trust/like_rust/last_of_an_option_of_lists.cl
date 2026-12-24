fn last(v: &Option<Vec<Vec<i64>>>) -> &Vec<i64> { let l = v.as_ref().unwrap(); let mut q = &l[0]; for x in l { q = x; } q }
fn main() { let s = Some(vec![vec![1], vec![2]]); println!("{:?}", last(&s)); let mut best: Option<&Vec<i64>> = None; let l = s.as_ref().unwrap(); for x in l { best = Some(x); } println!("{:?}", best); }
