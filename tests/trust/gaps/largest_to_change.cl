// What `max`, `min`, `max_by`, `min_by`, `reduce` and `last` of `iter_mut` find is changed where it is
fn p0() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().max() { *x = 0; } println!("{:?}", v); }
fn p1() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().min() { *x = 0; } println!("{:?}", v); }
fn p2() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().max_by_key(|x| **x) { *x = 0; } println!("{:?}", v); }
fn p3() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().max_by(|a, b| a.cmp(b)) { *x = 0; } println!("{:?}", v); }
fn p4() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().last() { *x = 0; } println!("{:?}", v); }
fn p5() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().filter(|x| **x < 3).max() { *x = 0; } println!("{:?}", v); }
fn p6() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().reduce(|a, b| if *a > *b { a } else { b }) { *x = 0; } println!("{:?}", v); }
fn p7() { let mut v = vec!["a".to_string(), "b".to_string()]; if let Some(x) = v.iter_mut().max() { x.push('!'); } println!("{:?}", v); }
fn p8() { let mut v = vec!["a".to_string(), "b".to_string()]; v.iter_mut().max().unwrap().push('!'); println!("{:?}", v); }
fn p9() { let mut v = vec![1, 2, 3]; *v.iter_mut().max().unwrap() = 0; println!("{:?}", v); }
fn p10() { let mut v = vec![(1, 5), (2, 4)]; if let Some(x) = v.iter_mut().max() { x.1 = 0; } println!("{:?}", v); }
fn p11() { let mut v = vec![(1, 5.0), (2, 4.0f64)]; if let Some(x) = v.iter_mut().max_by(|a, b| a.1.total_cmp(&b.1)) { x.1 = 0.0; } println!("{:?}", v); }
fn p12() { let mut v = vec![1, 2, 3]; if let Some(x) = v[..2].iter_mut().rev().min_by(|a, b| b.cmp(a)) { *x = 0; } println!("{:?}", v); }
fn p13() { let mut v = vec![1, 2, 3]; let m = v.iter_mut().max().unwrap(); *m += 1; println!("{}", *m); println!("{:?}", v); }
fn p14() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().skip(1).take(1).max() { *x = 0; } println!("{:?}", v); }
fn p15() { let mut v = vec![1, 2, 3]; if let Some(x) = v.iter_mut().map(|x| *x * 2).max() { println!("{}", x); } println!("{:?}", v); }
fn p16() { let mut v = vec![3, 1, 2]; fn f(v: &mut Vec<i32>) -> Option<&mut i32> { v.iter_mut().min() } if let Some(x) = f(&mut v) { *x = 7; } println!("{:?}", v); }
fn p17() { let mut v = vec![3, 1, 2]; fn f(v: &mut [i32]) -> &mut i32 { v.iter_mut().max_by(|a, b| a.cmp(b)).unwrap() } *f(&mut v) = 7; println!("{:?}", v); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); p7(); p8(); p9(); p10(); p11(); p12(); p13(); p14(); p15(); p16(); p17(); }
