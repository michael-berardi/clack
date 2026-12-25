use std::borrow::Cow;
#[derive(Clone, Debug)] struct C { n: i32 }
fn main() { let c = C { n: 1 }; let mut a: Cow<C> = Cow::Borrowed(&c); a.to_mut().n = 5; println!("{:?} {:?}", a.into_owned(), c); }
