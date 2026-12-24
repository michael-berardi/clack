trait P { fn put(&mut self, v: i64) -> i64; }
impl P for i64 { fn put(&mut self, v: i64) -> i64 { let o = *self; *self = v; o } }
impl<T> P for Option<T> { fn put(&mut self, v: i64) -> i64 { v } }
struct S { a: i64 }
impl P for S { fn put(&mut self, v: i64) -> i64 { self.a = v; v } }
struct G<T> { a: T }
impl<T: Clone> G<T> { fn put(&mut self, v: T) { self.a = v; } fn get(&self) -> T { self.a.clone() } }
fn main() {
    let mut s = S { a: 1 }; s.put(s.a + 1); println!("{}", s.a);
    let mut g = G { a: 1 }; g.put(g.get() + 1); println!("{}", g.a);
    let mut x = 4i64; x.put(x + 1); println!("{}", x);
    let mut o = Some(4i64); println!("{}", o.put(o.unwrap() + 1));
}
