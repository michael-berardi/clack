// Types without a `Debug`, which rustc refuses here: the text says it without the values.
struct Bare { n: i64 }
struct Half { b: Bare }
impl PartialEq for Bare { fn eq(&self, o: &Bare) -> bool { self.n == o.n } }
fn made(n: i64) -> Result<i64, Bare> { if n > 1 { Ok(n) } else { Err(Bare { n: n }) } }
fn t<F: FnOnce()>(f: F) { match std::panic::catch_unwind(f) { Ok(_) => println!("ok"), Err(p) => println!("<{}>", said(p)) } }
fn main() {
    t(|| { made(1).unwrap(); });
    t(|| { made(1).expect("a number"); });
    t(|| { let r: Result<Half, i64> = Ok(Half { b: Bare { n: 1 } }); r.unwrap_err(); });
    t(|| { assert_eq!(Bare { n: 1 }, Bare { n: 2 }); });
    t(|| { assert_ne!(Bare { n: 1 }, Bare { n: 1 }, "both {}", 1); });
    t(|| { let r: Result<i64, Vec<Bare>> = Err(vec![Bare { n: 1 }]); r.unwrap(); });
}
