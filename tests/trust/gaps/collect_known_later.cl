use std::collections::HashSet;
fn take<T: Default>() -> T { T::default() }
fn all<T, F: FnMut(i64) -> Result<T, String>>(mut f: F) -> std::vec::IntoIter<Result<T, String>> { vec![f(1), f(2)].into_iter() }
fn a() -> Result<HashSet<String>, String> { all(|_| Ok(take())).collect() }
fn b() -> Result<HashSet<String>, String> { let result: Result<HashSet<String>, String> = all(|_| Ok(take())).collect(); result }
fn c() -> HashSet<String> { let r = vec![1, 2].into_iter().map(|_| take()).collect(); r }
fn main() { println!("{} {} {}", a().unwrap().len(), b().unwrap().len(), c().len()); }
