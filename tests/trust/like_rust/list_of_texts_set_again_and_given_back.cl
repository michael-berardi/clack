struct N { kids: Vec<Vec<String>> }
fn longest(n: &N) -> &Vec<String> { let mut q = &n.kids[0]; for k in n.kids.iter() { if k.len() > q.len() { q = k; } } q }
fn opt(n: &N) -> Option<&Vec<String>> { let mut q = None; for k in &n.kids { if k.len() > 1 { q = Some(k); } } q }
fn two(n: &N) -> (&Vec<String>, &Vec<String>) { let mut a = &n.kids[0]; let mut b = &n.kids[1]; std::mem::swap(&mut a, &mut b); (a, b) }
fn main() { let n = N { kids: vec![vec!["a".to_string()], vec!["b".to_string(), "c".to_string()]] }; println!("{:?} {:?} {:?}", longest(&n), opt(&n), two(&n)); }
