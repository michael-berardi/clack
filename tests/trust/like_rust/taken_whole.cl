// `scan`, a boxed iterator, a `VecDeque` by its index, `mem::forget`, `Box<str>`.
mod scan1 {
use std::collections::VecDeque; struct D(i32); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } }
fn evens() -> Box<dyn Iterator<Item = i32>> { Box::new((0..10).filter(|x| x % 2 == 0)) }
pub fn main() { let v: Vec<i32> = vec![1, 2, 3, 4].iter().scan(0, |s, x| { *s += x; if *s > 6 { None } else { Some(*s) } }).collect(); println!("{:?}", v); println!("{}", evens().map(|x| x + 1).sum::<i32>()); let mut e = evens(); e.next(); println!("{:?}", e.collect::<Vec<_>>()); let mut q: VecDeque<String> = VecDeque::new(); q.push_back("b".into()); q.push_front("a".into()); q[1].push('!'); println!("{} {}", q[0], q[1]); let mut n: VecDeque<i32> = (0..3).collect(); n[2] += 5; n.pop_front(); println!("{} {:?}", n[1], n); std::mem::forget(D(1)); let _d = D(2); let b: Box<str> = "hey".into(); let c: Box<[i32]> = vec![1, 2].into_boxed_slice(); println!("{} {} {:?}", b, b.len(), c); let x: String = b.into_string(); println!("{}", x); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { scan1::main(); }
