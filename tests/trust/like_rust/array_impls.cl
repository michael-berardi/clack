use std::collections::HashMap;
trait Bytes { fn list(&self) -> Vec<u8>; fn name(&self) -> String { format!("{} long", self.list().len()) } }
impl Bytes for Vec<u8> { fn list(&self) -> Vec<u8> { self.clone() } }
impl<const N: usize> Bytes for [u8; N] { fn list(&self) -> Vec<u8> { let mut v = self.to_vec(); v.push(N as u8); v } }
impl<T: Bytes> Bytes for &T { fn list(&self) -> Vec<u8> { (**self).list() } }
impl Bytes for String { fn list(&self) -> Vec<u8> { self.as_bytes().to_vec() } }
impl<T: Bytes> Bytes for Option<T> { fn list(&self) -> Vec<u8> { match self { Some(t) => t.list(), None => vec![] } } }
fn length<T: Bytes>(x: T) -> usize { x.list().len() }
fn all(x: &[&dyn Bytes]) -> usize { x.iter().map(|b| b.list().len()).sum() }

trait Kind { const NAME: &'static str; fn kind(&self) -> &'static str { Self::NAME } fn new() -> Self; }
impl<T> Kind for Vec<T> { const NAME: &'static str = "list"; fn new() -> Self { Vec::new() } }
impl Kind for [i32; 2] { const NAME: &'static str = "pair"; fn new() -> Self { [4, 5] } }
impl Kind for [i32; 3] { const NAME: &'static str = "three"; fn new() -> Self { [7, 8, 9] } }
fn of<K: Kind>(_: &K) -> &'static str { K::NAME }

struct Pair<A, B> { a: Vec<A>, b: Option<B> }
struct Key([u8; 4]);
impl From<[u8; 4]> for Key { fn from(k: [u8; 4]) -> Key { Key(k) } }
impl From<Vec<u8>> for Key { fn from(k: Vec<u8>) -> Key { Key([k[0], 0, 0, 0]) } }
fn main() {
    println!("{} {}", length(vec![1u8, 2]), length([0u8; 3])); println!("{}", length(b"abc"));
    println!("{} {}", [1u8, 2].name(), vec![1u8, 2].name());
    let v = vec![1u8]; let a = [1u8, 2, 3]; println!("{} {} {}", length(&v), length(&a), length(Some([1u8])));
    println!("{}", all(&[&v, &a, &"four".to_string(), &Some(vec![9u8])]));
    println!("{} {} {}", of(&vec!['a']), of(&[1, 2]), of(&[1, 2, 3]));
    println!("{} {:?} {:?}", [1, 2].kind(), <[i32; 3]>::new(), <[i32; 2] as Kind>::new());
    let k: Key = [1u8, 2, 3, 4].into(); let l: Key = vec![9u8].into(); println!("{:?} {:?} {:?}", k.0, l.0, Key::from([5u8; 4]).0);
    let boxed: Vec<Box<dyn Bytes>> = vec![Box::new([1u8, 2]), Box::new(vec![1u8, 2])]; for b in &boxed { println!("{}", b.name()); }
    let p = Pair::<i32, String> { a: Vec::new(), b: None }; println!("{:?} {:?}", p.a, p.b);
    let q = Pair::<_, u8> { a: vec!["x"], b: None }; println!("{:?} {:?}", q.a, q.b);
    let mut m: HashMap<[u8; 2], Vec<u8>> = HashMap::new(); m.insert([1, 2], [1u8, 2].list()); println!("{:?}", m[&[1u8, 2]]);
}
