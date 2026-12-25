struct D { n: i64 }
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.n); } }
fn mk(n: i64) -> Result<(D, i64), String> { Ok((D { n: n }, 5)) }
fn main() {
    let (s, k) = mk(1).unwrap(); println!("a {} {}", s.n, k); drop(s); println!("b");
    let p = mk(2).unwrap(); let t = p.0; println!("c {}", t.n); drop(t); println!("d");
    let (_, j) = mk(3).unwrap(); println!("e {}", j); more();
}
struct H { d: D, s: String }
fn more() {
    let d = D { n: 10 }; let e = D { n: 11 }; let t = (d, 1, e); println!("t {}", t.0.n); let (x, _, _) = t; println!("x {}", x.n);
    let o = Some(D { n: 12 }); if let Some(d) = o { println!("o {}", d.n); } println!("after o");
    let v = vec![(D { n: 13 }, "a".to_string()), (D { n: 14 }, "b".to_string())]; for (d, s) in v { println!("{} {}", d.n, s); }
    let h = H { d: D { n: 15 }, s: "h".to_string() }; let H { d, s } = h; println!("{} {}", s, d.n);
    let b = Box::new(D { n: 16 }); println!("b {}", b.n); let r = std::rc::Rc::new((D { n: 17 }, 1)); println!("r {}", r.0.n);
    let nested = ((D { n: 18 }, 2), D { n: 19 }); let ((a, _), c) = nested; println!("n {} {}", a.n, c.n);
    let y = { let q = D { n: 20 }; (q, 3) }; println!("y {}", y.0.n);
    let m = match mk(21) { Ok((d, n)) => (n, d), Err(_) => return }; println!("m {}", m.1.n);
}
