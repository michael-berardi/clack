// A part of a list is changed in place by for, and what a Cow owns by to_mut.
use std::borrow::Cow;
#[derive(Clone, Debug)] struct R { n: i32, s: Option<String> }
#[derive(Clone, Debug)] struct Usage { timed: Vec<R> }
#[derive(Clone, Debug)] struct Cached { usage: Usage }
fn mark(cached: &mut Cow<'_, Cached>, first: usize) { if cached.usage.timed[first..].iter().any(|r| r.n > 1) { for r in &mut cached.to_mut().usage.timed[first..] { if r.n > 1 { r.s = Some("x".into()); } } } }
fn from(n: &mut i32) -> usize { *n += 1; 1 }
fn part(v: &mut [i32]) { for x in &mut v[1..] { *x = -*x; } for x in v[..1].iter_mut() { *x = 0; } }
fn main() {
    let own = Cached { usage: Usage { timed: vec![R { n: 5, s: None }, R { n: 1, s: None }, R { n: 3, s: None }] } }; let mut c = Cow::Borrowed(&own); mark(&mut c, 1); println!("{:?}", c.usage.timed); println!("{:?}", own.usage.timed);
    let mut v = vec![(1, 'a'), (2, 'b'), (3, 'c'), (4, 'd')]; let mut calls = 0;
    'o: for (n, ch) in &mut v[from(&mut calls)..=3] { for _ in 0..2 { if *ch == 'c' { continue 'o; } *n += 10; } if *ch == 'd' { break; } } println!("{:?} {}", v, calls);
    let mut g = vec![vec![1, 2, 3], vec![4, 5, 6]]; for row in &mut g[1..] { for x in &mut row[..2] { *x *= 2; } } println!("{:?}", g);
    let mut a = [1, 2, 3, 4]; part(&mut a); println!("{:?}", a); for x in &mut a[4..] { *x = 9; } println!("{:?}", a);
    let mut names = vec![String::from("a"), String::from("b")]; for s in names[1..].iter_mut() { s.push('!'); } println!("{:?}", names);
    let r = std::panic::catch_unwind(|| { let mut v = vec![1, 2]; for x in &mut v[1..3] { *x = 0; } v.len() }); println!("{}", r.is_err());
}
