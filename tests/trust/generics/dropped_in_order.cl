use std::fmt;
struct G { n: i64 }
impl Drop for G { fn drop(&mut self) { println!("drop {}", self.n); } }
impl Clone for G { fn clone(&self) -> G { println!("clone"); G { n: self.n + 100 } } }
impl PartialEq for G { fn eq(&self, o: &G) -> bool { self.n % 10 == o.n % 10 } }
impl fmt::Debug for G { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { write!(f, "G<{}>", self.n) } }
struct Unit;
impl Drop for Unit { fn drop(&mut self) { println!("drop unit"); } }
#[derive(Debug, Clone, PartialEq)]
struct Holder { g: G, s: String }
struct Guard<T> { v: T }
impl<T> Drop for Guard<T> { fn drop(&mut self) { println!("guard"); } }
enum En { A(i64), B }
impl Drop for En { fn drop(&mut self) { match self { En::A(n) => println!("A{}", n), En::B => println!("B") } } }
fn make(n: i64) -> G { G { n: n } }
fn eat(g: G) { println!("eat {}", g.n); }
fn early(k: i64) -> i64 { let _a = G { n: k }; if k > 5 { return 1; } let _b = G { n: k + 1 }; 2 }
fn main() {
    let a = make(1); let b = G { n: 2 };
    eat(a);
    { let c = G { n: 3 }; println!("in {}", c.n); }
    drop(b);
    println!("-- vec"); let mut v = vec![G { n: 4 }, G { n: 5 }]; let p = v.pop(); println!("popped {:?} {:?}", p, v);
    v.push(make(6)); v[0] = G { n: 7 }; println!("-- hold");
    let h = Holder { g: G { n: 8 }, s: "x".to_string() }; let k = h.clone(); println!("{:?} {}", k, h == k);
    println!("-- early"); println!("{} {}", early(6), early(1));
    let _u = Unit; let _g = Guard { v: "s".to_string() }; let _e = En::A(3); let _f = En::B;
    let mut z = G { n: 20 }; z = G { n: 21 }; println!("-- set {}", z.n);
    let o = Some(G { n: 30 }); if let Some(g) = o { println!("has {}", g.n); }
    let w = v.clone(); println!("{}", w.len()); v.clear(); println!("-- end");
}
