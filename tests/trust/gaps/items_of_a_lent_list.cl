// `into_iter` of a list that is only lent gives references, also where an iterator with a name is asked for the rest: numbers are of the type that is collected
fn p0() { let v = vec![1, 2]; let it = v.iter(); let r = it.collect::<Vec<&i32>>(); println!("{:?}", r); }
fn p1() { let v = vec![vec![1], vec![2]]; let it = v.iter(); let r: Vec<&Vec<i32>> = it.rev().skip(1).collect(); println!("{:?}", r); }
fn p2() { let v = vec![vec![1], vec![2]]; let it = v.iter(); let r: Vec<&Vec<i32>> = it.skip(1).collect(); println!("{:?}", r); }
fn p3() { let v = vec![vec![1], vec![2]]; let it = v.iter(); let r: Vec<&Vec<i32>> = it.collect(); println!("{:?}", r); }
fn p4() { let v = vec![1, 2]; let it = v.iter(); let r: Vec<&u8> = it.collect(); println!("{:?}", r); }
fn p5() { let v = [1, 2]; let it = v.iter(); let r: Vec<&i32> = it.collect(); println!("{:?}", r); }
fn p6() { let v = vec![1.5]; let it = v.iter(); let r: Vec<&f32> = it.collect(); println!("{:?}", r); }
fn p7() { let v = vec![1, 2]; let it = v.iter(); let r: Vec<&i32> = it.skip(1).collect(); println!("{:?}", r); }
fn p8() { let v = vec![1, 2]; let it = v.iter(); let r: Vec<&i32> = it.filter(|x| **x > 1).collect(); println!("{:?}", r); }
fn p9() { let v = vec![1, 2]; let mut it = v.iter(); let r: &i32 = it.next().unwrap(); println!("{:?}", r); }
fn p10() { let v = vec![1, 2]; let it = v.iter(); let r: std::collections::HashSet<&i32> = it.collect(); println!("{:?}", r.len()); }
fn p11() { let v = vec![1, 2]; let it = v.iter(); let r = it.collect::<Vec<&i32>>(); println!("{}", std::mem::size_of_val(&v[0])); }
fn p12() { let v = vec![1, 2]; let w = &v; let r: Vec<&i32> = w.into_iter().collect(); println!("{:?}", r); }
fn p13() { let v = vec![1, 2]; let r: Vec<&i32> = (&v).into_iter().collect(); println!("{:?}", r); }
fn p14() { let v = vec![1, 2]; let w = &v; let r: Vec<&i32> = w.into_iter().filter(|x| **x > 1).collect(); println!("{:?}", r); }
fn p15() { let v = vec![1, 2]; let w = &v; let r: Vec<i32> = w.into_iter().map(|x| x + 1).collect(); println!("{:?} {:?}", r, v); }
fn p16() { let mut v = vec![1, 2]; { let w = &mut v; w.into_iter().for_each(|x| *x += 1); } println!("{:?}", v); }
fn p17() { let v = vec![String::from("a")]; let w = &v; let r: Vec<&String> = w.into_iter().collect(); println!("{:?} {:?}", r, v); }
fn p18() { let v = vec![String::from("a")]; let it = v.iter(); let r: Vec<&String> = it.collect(); println!("{:?} {:?}", r, v); }
fn p19() { let v = vec![1, 2]; let it = v.iter(); let (a, b): (Vec<&i32>, Vec<&i32>) = it.partition(|x| **x > 1); println!("{:?} {:?}", a, b); }
fn p20() { let v = vec![1, 2]; let it = v.iter(); let r: Vec<(usize, &i32)> = it.enumerate().collect(); println!("{:?}", r); }
fn p21() { let v = vec![1, 2]; let it = v.iter(); let m = it.max(); println!("{:?}", m); }
fn p22() { let mut v = vec![3, 2]; let it = v.iter_mut(); it.for_each(|x| *x *= 2); println!("{:?}", v); }
fn p23() { let v = vec![1, 2]; let it = v.iter(); let r = it.fold(0i32, |a, b| a + b); println!("{:?}", r); }
fn p24() { let v = vec![1, 2]; let it = v.iter(); let r: Option<Vec<&i32>> = it.map(|x| Some(x)).collect(); println!("{:?}", r); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); p7(); p8(); p9(); p10(); p11(); p12(); p13(); p14(); p15(); p16(); p17(); p18(); p19(); p20(); p21(); p22(); p23(); p24(); }
