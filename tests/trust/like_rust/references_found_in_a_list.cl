#[derive(Debug)] struct O { a: Vec<i64> }
fn h<'a>(v: Vec<&'a O>) -> Option<&'a O> { let n = v.iter().find(|x| x.a.len() > 0); n.copied() }
fn i<'a>(v: Vec<&'a O>) -> Option<&'a O> { v.iter().copied().find(|x| x.a.len() > 0) }
fn j<'a>(v: Vec<&'a O>) -> &'a O { let n = v.iter().find(|x| x.a.len() > 0).unwrap(); *n }
fn k<'a>(v: Vec<&'a O>) -> &'a O { v.iter().max_by_key(|x| x.a.len()).unwrap() }
fn l<'a>(v: &[&'a O]) -> &'a O { v.iter().find(|x| x.a.len() > 0).unwrap() }
fn m<'a>(v: &[&'a O]) -> Option<&'a O> { v.iter().find(|x| x.a.len() > 0).copied() }
fn main() { let o = O { a: vec![1] }; let g; { let v = vec![&o]; g = m(&v); println!("{:?}", l(&v)); } println!("{:?} {:?} {:?} {:?} {:?}", h(vec![&o]), i(vec![&o]), j(vec![&o]), k(vec![&o]), g); }
