use std::borrow::Cow;
#[derive(Clone, Debug)] struct R { n: u32, s: String }
#[derive(Clone, Debug)] struct U { timed: Vec<R> }
#[derive(Clone, Debug)] struct C { usage: U }
fn go(mut cached: Cow<C>, first: usize) -> C { for record in &mut cached.to_mut().usage.timed[first..] { record.n += 1; record.s.push('x'); } cached.into_owned() }
fn main() { let c = C { usage: U { timed: vec![R { n: 1, s: "a".into() }, R { n: 2, s: "b".into() }] } }; println!("{:?}", go(Cow::Borrowed(&c), 1)); println!("{:?}", c); }
