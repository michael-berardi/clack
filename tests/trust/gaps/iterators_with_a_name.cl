// An iterator that has a name: taken from its end, cloned in a closure, and stepped by a closure that is kept.
use std::sync::Mutex;
fn main() {
    let _m = Mutex::new(1); let v = vec![1, 2, 3];
    let it = v.iter(); println!("{:?} {:?}", it.rev().next(), v);
    let it = v.iter(); let r: Vec<i32> = it.rev().map(|x| x * 2).collect(); println!("{:?} {:?}", r, v);
    let names = vec!["a".to_string(), "b".to_string()]; let it = names.iter(); for x in it.rev() { print!("{x} "); } println!("{}", names.len());
    let it = v.iter(); let has = |k: i32| it.clone().any(|x| *x == k); println!("{} {}", has(2), has(9));
    let it = v.iter(); let above = |k: i32| it.clone().filter(|x| **x > k).count(); println!("{} {}", above(2), above(0));
    let mut it = "a b c".split(' '); let mut two = || (it.next(), it.next()); println!("{:?} {:?}", two(), two());
    let mut it = v.clone().into_iter(); { let mut one = || it.next(); one(); } println!("{:?} {:?}", it.next(), it.next());
    let mut c = "key=value".chars(); let mut part = || { let mut k = String::new(); while let Some(x) = c.next() { if x == '=' { break; } k.push(x); } k }; let k = part(); let w = part(); println!("{k} {w}");
}
