use std::collections::*;
trait Name { fn name(&self) -> String; }
impl Name for u8 { fn name(&self) -> String { format!("u8 {}", self) } }
impl Name for u64 { fn name(&self) -> String { format!("u64 {}", self) } }
impl<T: Name + ?Sized> Name for &T { fn name(&self) -> String { (**self).name() } }
impl<T: Name> Name for Vec<T> { fn name(&self) -> String { self.iter().map(|x| x.name()).collect::<Vec<_>>().join(" ") } }
impl<T: Name> Name for Option<T> { fn name(&self) -> String { match self { Some(x) => x.name(), None => "none".to_string() } } }
trait Only { fn only(&self) -> usize; } impl Only for i32 { fn only(&self) -> usize { std::mem::size_of::<Self>() } }
trait Real { fn real(&self) -> usize; } impl Real for f32 { fn real(&self) -> usize { std::mem::size_of::<Self>() } }
fn name<T: Name>(t: T) -> String { t.name() }
fn only<T: Only>(t: T) -> usize { t.only() }
fn real<T: Real>(t: T) -> usize { t.real() }
fn byte(b: u8) -> u8 { b }
struct Of<T> { t: T } impl<T: Name> Of<T> { fn say(&self) -> String { self.t.name() } }
fn main() {
    let n = 3; println!("{}", name(n)); println!("{}", byte(n));
    let list = vec![1, 2]; println!("{}", name(&list)); let _b: &Vec<u64> = &list;
    let o = Some(7); println!("{}", name(&o)); if let Some(x) = o { byte(x); }
    println!("{} {}", only(5), real(1.5));
    let m = 9; let k = Of { t: m }; println!("{}", k.say()); let _z: u64 = m;
    let sets = vec![BTreeSet::from([3, 1]), BTreeSet::from([7])]; let all: Vec<i32> = sets.into_iter().flat_map(|x| x).collect(); println!("{:?}", all);
    let l = vec![3, 1, 2]; println!("{}", only(l[0])); let big = l.iter().max(); println!("{:?}", big.map(|x| only(*x)));
}
