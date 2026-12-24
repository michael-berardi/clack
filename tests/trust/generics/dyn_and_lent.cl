use std::fmt::Debug;
trait Animal { fn name(&self) -> String; fn noise(&self) -> &str { "..." } fn rename(&mut self, n: &str); }
struct Dog { n: String } struct Cat { n: String, lives: i64 }
impl Animal for Dog { fn name(&self) -> String { self.n.clone() } fn noise(&self) -> &str { "woof" } fn rename(&mut self, n: &str) { self.n = n.to_string(); } }
impl Animal for Cat { fn name(&self) -> String { format!("{}{}", self.n, self.lives) } fn rename(&mut self, n: &str) { self.n = n.to_string(); self.lives -= 1; } }
fn speak(a: &dyn Animal) -> String { format!("{} {}", a.name(), a.noise()) }
fn poke(a: &mut dyn Animal) { a.rename("p"); }
fn make(cat: bool) -> Box<dyn Animal> { if cat { Box::new(Cat { n: "c".into(), lives: 9 }) } else { Box::new(Dog { n: "d".into() }) } }
struct Counter { n: i64 }
impl Iterator for Counter { type Item = i64; fn next(&mut self) -> Option<i64> { if self.n < 4 { self.n += 1; Some(self.n) } else { None } } }
fn first_of<I: Iterator<Item = i64>>(mut it: I) -> Option<i64> { it.next() }
trait Store { type Key; type Val: Debug; fn put(&mut self, k: Self::Key, v: Self::Val); fn all(&self) -> Vec<String>; }
struct Mem { m: Map<String, i64> }
impl Store for Mem { type Key = String; type Val = i64; fn put(&mut self, k: String, v: i64) { self.m.insert(k, v); } fn all(&self) -> Vec<String> { let mut o: Vec<String> = Vec::new(); for (k, v) in &self.m { o.push(format!("{}={}", k, v)); } o.sort(); o } }
fn fill<S: Store<Key = String, Val = i64>>(s: &mut S) { s.put("a".to_string(), 1); s.put("b".to_string(), 2); }
trait Ext { fn twice(&self) -> Self; } impl Ext for i64 { fn twice(&self) -> i64 { self * 2 } } impl Ext for String { fn twice(&self) -> String { format!("{}{}", self, self) } }
fn main() {
    let mut zoo: Vec<Box<dyn Animal>> = vec![make(true), make(false)]; for a in &zoo { println!("{}", speak(a.as_ref())); } for a in zoo.iter_mut() { a.rename("z"); } poke(zoo[0].as_mut()); for a in zoo.iter() { println!("{}", a.name()); }
    for x in (Counter { n: 1 }) { print!("{} ", x); } println!("{:?}", first_of(Counter { n: 2 }));
    let mut m = Mem { m: Map::new() }; fill(&mut m); println!("{:?}", m.all()); println!("{} {}", 4i64.twice(), "ab".to_string().twice());
}
