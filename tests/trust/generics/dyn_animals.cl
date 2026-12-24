trait Animal { fn name(&self) -> String; fn grow(&mut self) {} }
struct Dog { n: i64 } struct Cat;
impl Animal for Dog { fn name(&self) -> String { format!("dog{}", self.n) } fn grow(&mut self) { self.n += 1; } }
impl Animal for Cat { fn name(&self) -> String { "cat".to_string() } }
impl Drop for Dog { fn drop(&mut self) { println!("bye {}", self.n); } }
struct Count { n: i64 }
impl Iterator for Count { type Item = i64; fn next(&mut self) -> Option<i64> { if self.n < 3 { self.n += 1; Some(self.n) } else { None } } }
fn total<I: Iterator<Item = i64>>(it: I) -> i64 { let mut t = 0; for x in it { t += x; } t }
fn say(a: &dyn Animal) { println!("say {}", a.name()); }
fn main() {
    let mut v: Vec<Box<dyn Animal>> = vec![Box::new(Dog { n: 1 }), Box::new(Cat)];
    for a in v.iter_mut() { a.grow(); }
    for a in &v { println!("{}", a.name()); }
    say(&Dog { n: 9 }); say(v[1].as_ref());
    for x in (Count { n: 0 }) { println!("{}", x); }
    println!("{}", total(Count { n: 1 }));
}
