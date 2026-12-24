// A part of a list is walked where it is: nothing is copied, what is changed is changed in the list, what is found lies in it
fn p0() { let mut v = vec![1, 2, 3]; v[1..].iter_mut().for_each(|x| *x += 1); println!("{:?}", v); }
fn p1() { let mut v = vec![1, 2, 3]; for x in v[1..].iter_mut() { *x += 1; } println!("{:?}", v); }
fn p2() { let mut v = vec![1, 2, 3]; for (i, x) in v[1..].iter_mut().enumerate() { *x += i; } println!("{:?}", v); }
fn p3() { let mut v = vec![1, 2, 3]; if let Some(x) = v[1..].iter_mut().find(|x| **x == 2) { *x = 9; } println!("{:?}", v); }
fn p4() { let mut v = vec![1, 2, 3]; let s: &mut [i32] = &mut v; s[..2].iter_mut().rev().for_each(|x| *x *= 5); println!("{:?}", v); }
fn p5() { let mut v = vec![1, 2, 3]; let w = vec![5, 6]; v[1..].iter_mut().zip(w[..].iter()).for_each(|(a, b)| *a += b); println!("{:?}", v); }
fn p6() { let mut v = vec!["a".to_string(), "b".to_string()]; v[1..].iter_mut().for_each(|x| x.push('!')); println!("{:?}", v); }
fn p7() { let v = vec!["b".to_string(), "a".to_string()]; let m: Vec<&String> = v[..].iter().rev().collect(); println!("{:?}", m); }
fn p8() { let v = vec!["b".to_string(), "a".to_string()]; let m = v[1..].iter().zip(v[..1].iter()).last(); println!("{:?}", m); }
fn p9() { let v = vec!["b".to_string(), "a".to_string()]; let mut it = v[1..].iter(); println!("{:?} {:?}", it.next(), it.next()); }
fn p10() { let v = vec!["b".to_string(), "a".to_string(), "c".to_string()]; let it = v[1..].iter().peekable(); let m: Vec<&String> = it.collect(); println!("{:?}", m); }
fn p11() { let v = vec!["b".to_string(), "a".to_string(), "c".to_string()]; let m = v[..1].iter().chain(v[2..].iter()).max(); println!("{:?}", m); }
fn p12() { let v = vec![vec![3, 4], vec![1, 2]]; let m = v[1][..1].iter().next(); println!("{:?}", m); }
fn p13() { let v = vec!["b".to_string(), "a".to_string()]; fn f(v: &[String]) -> Option<&String> { v[1..].iter().next() } println!("{:?}", f(&v)); }
fn p14() { let v = vec!["b".to_string(), "a".to_string()]; fn f(v: &[String]) -> Option<&String> { v[1..].iter().filter(|x| x.len() > 0).min() } println!("{:?}", f(&v)); }
fn p15() { let v = vec!["b".to_string(), "a".to_string()]; fn f(v: &[String]) -> Vec<&str> { v[1..].iter().map(|x| x.as_str()).collect() } println!("{:?}", f(&v)); }
fn p16() { let mut v = vec![3, 1, 2]; v[1..].sort(); println!("{:?}", v); v[..2].reverse(); println!("{:?}", v); v[1..].swap(0, 1); println!("{:?}", v); v[..2].fill(7); println!("{:?}", v); }
fn p17() { let a = [3, 1, 2]; println!("{:?} {:?}", a[1..].iter().max(), a[..2].iter().min_by(|x, y| y.cmp(x))); }
fn p18() { let s = String::from("a b c"); println!("{:?}", s[2..].split(' ').max()); println!("{:?}", s[2..].chars().rev().collect::<String>()); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); p7(); p8(); p9(); p10(); p11(); p12(); p13(); p14(); p15(); p16(); p17(); p18(); }
