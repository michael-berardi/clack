// `&self` of a `G` that is a `&T` is what the trait does for the `&T`; of a `&&T` too; and what clone() of such a G gives.
#[derive(Debug, PartialEq)] struct P { n: i32 }
impl Clone for P { fn clone(&self) -> P { println!("cloned"); P { n: self.n } } }
fn f<T: Clone>(t: T) -> (T, T) { (t.clone(), t) }
trait Go { fn n(&self) -> i32; fn all(&self) -> i32 { self.n() * 2 } }
impl Go for P { fn n(&self) -> i32 { self.n } }
impl<T: Go> Go for &T { fn n(&self) -> i32 { (**self).n() + 100 } }
impl<T: Go> Go for &mut T { fn n(&self) -> i32 { (**self).n() + 1000 } }
struct L<G> { g: G, l: Vec<G> }
impl<G: Go> L<G> { fn sum(&self) -> i32 { let mut s = self.g.n() + self.g.all(); for x in &self.l { s += x.n(); } for x in self.l.iter() { s += x.all(); } s } }
fn say<G: Go>(g: &G) -> i32 { g.n() }
fn both<G: Go, H: Go>(g: G, h: H) -> i32 { let k = &g; k.n() + h.n() }
fn main() {
    let p = P { n: 1 }; let (a, b) = f(&p); println!("{:?} {:?}", a, b); let (a, b) = f(P { n: 2 }); println!("{}", a == b);
    println!("{} {} {}", say(&p), say(&&p), both(&p, P { n: 5 })); println!("{} {}", (&p).n(), (&&p).n());
    println!("{} {}", L { g: &p, l: vec![&p, &p] }.sum(), L { g: P { n: 1 }, l: vec![] }.sum()); let mut q = P { n: 7 }; println!("{}", both(&mut q, &p)); println!("{}", (&p).all());
}
