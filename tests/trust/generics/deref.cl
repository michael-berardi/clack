use std::ops::{Deref, DerefMut};
struct Guard { v: Vec<i64>, n: String }
impl Deref for Guard { type Target = Vec<i64>; fn deref(&self) -> &Vec<i64> { &self.v } }
impl DerefMut for Guard { fn deref_mut(&mut self) -> &mut Vec<i64> { &mut self.v } }
struct Handle<T> { id: T, k: i64 } impl<T: Clone> Handle<T> { fn id(&self) -> T { self.id.clone() } fn up(&mut self) { self.k += 1; } }
struct Run<T> { h: Handle<T> } impl<T> Deref for Run<T> { type Target = Handle<T>; fn deref(&self) -> &Handle<T> { &self.h } } impl<T> DerefMut for Run<T> { fn deref_mut(&mut self) -> &mut Handle<T> { &mut self.h } }
struct N(i64); impl Deref for N { type Target = i64; fn deref(&self) -> &i64 { &self.0 } } impl DerefMut for N { fn deref_mut(&mut self) -> &mut i64 { &mut self.0 } }
fn show(h: &Handle<String>) -> String { h.id() }
fn sum(v: &Vec<i64>) -> i64 { let mut s = 0; for x in v { s += x; } s }
fn main() { let mut g = Guard { v: vec![1], n: "g".to_string() }; g.push(4); println!("{} {:?} {} {}", g.len(), *g, g.n, sum(&g)); let mut r = Run { h: Handle { id: "a".to_string(), k: 1 } }; r.up(); println!("{} {} {}", r.id(), r.k, show(&r)); let mut n = N(4); *n += 2; println!("{} {}", *n, *n * 2); *n = 9; println!("{}", n.0); }
