fn g(p: &&str) -> bool { p.len() == 1 } fn h(p: &str) -> bool { p.len() == 1 } fn t<T: AsRef<str>>(p: T) -> bool { p.as_ref().len() == 1 }
fn n(p: &i32) -> bool { *p > 1 } fn nn(p: &&i32) -> bool { **p > 1 } fn s(p: &String) -> bool { p.len() == 1 }
fn main() { let v = vec!["a", "bc"]; println!("{} {} {}", v.iter().filter(|p| g(p)).count(), v.iter().filter(|p| h(p)).count(), v.iter().filter(|p| t(p)).count());
 println!("{:?} {:?}", v.clone().into_iter().find(|p| g(p)), v.into_iter().find(|p| h(p))); let k = [1, 2, 3]; println!("{} {} {}", k.iter().filter(|p| n(p)).count(), k.iter().filter(|p| nn(p)).count(), k.into_iter().filter(|p| n(p)).count());
 let w = vec!["a".to_string(), "bc".to_string()]; println!("{} {}", w.iter().filter(|p| s(p)).count(), w.iter().filter(|p| h(p)).count()); println!("{:?}", w.into_iter().find(|p| s(p))); }
