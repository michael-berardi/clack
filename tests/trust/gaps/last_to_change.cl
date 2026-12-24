// The last of `iter_mut` is changed where it is, also with type parameters around
fn same<T>(x: T) -> T { x }
fn p0() { let mut v = same(vec![1, 2, 3]); if let Some(x) = v.iter_mut().last() { *x = 0; } println!("{:?}", v); }
fn p1() { let mut v = same(vec!["a".to_string()]); if let Some(x) = v.iter_mut().last() { x.push('!'); } println!("{:?}", v); }
fn p2() { let mut v = same(vec![1, 2, 3]); *v.iter_mut().last().unwrap() = 0; println!("{:?}", v); }
fn p3() { let mut v = same(vec![1, 2, 3]); if let Some(x) = v[..2].iter_mut().last() { *x = 0; } println!("{:?}", v); }
fn p4() { let mut v = same(vec![1, 2, 3]); { let s = &mut v; if let Some(x) = s.iter_mut().last() { *x = 0; } } println!("{:?}", v); }
fn p5() { let mut v = same(vec![vec![1], vec![2]]); for x in v.iter_mut().last().unwrap().iter_mut() { *x += 1; } println!("{:?}", v); }
fn p6() { let mut v = same([1, 2, 3]); if let Some(x) = v.iter_mut().last() { *x = 0; } println!("{:?}", v); }
fn p7() { let mut v = same(vec!["a".to_string(), "b".to_string()]); fn f(v: &mut [String]) { if let Some(x) = v.iter_mut().last() { x.push('!'); } } f(&mut v); f(&mut v[..1]); println!("{:?}", v); }
fn p8() { let mut v = same(vec!["a".to_string(), "b".to_string()]); if let Some(x) = v.iter_mut().rev().next() { x.push('!'); } println!("{:?}", v); }
fn p9() { let mut v = same(vec!["a".to_string(), "b".to_string()]); if let Some(x) = v.iter_mut().rev().max() { x.push('!'); } println!("{:?}", v); }
fn p10() { let mut v = same(vec!["a".to_string(), "b".to_string()]); if let Some(x) = v.iter_mut().skip(1).last() { x.push('!'); } println!("{:?}", v); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); p7(); p8(); p9(); p10(); }
