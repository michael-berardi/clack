// The text of `expect` is worked out before the value is looked at, once, and what a value holds is dropped once.
struct D(&'static str);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
#[derive(Debug)] struct Why { of: D2 }
#[derive(Debug)] struct D2 { n: i32 }
impl Drop for D2 { fn drop(&mut self) { println!("drop D2 {}", self.n); } }
fn text(n: &mut i32) -> String { *n += 1; println!("text {}", n); format!("t{}", n) }
fn value(ok: bool) -> Result<i32, Why> { println!("value"); if ok { Ok(1) } else { Err(Why { of: D2 { n: 7 } }) } }
fn t<F: FnOnce()>(f: F) { match std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)) { Ok(_) => println!("ok"), Err(p) => println!("<{}>", said(p)) } }
fn main() {
    let mut n = 0;
    println!("{}", value(true).expect(&text(&mut n)));
    t(|| { let _d = D("held"); value(false).expect(&text(&mut n)); });
    t(|| { let _d = D("a"); let l = vec![D2 { n: 1 }]; assert!(l.len() == 2, "{} of {:?}", l.len(), l); });
    println!("{}", n);
    let mut left = 0; for i in 0..1000i64 { let r: Result<i64, String> = if i % 2 == 0 { Ok(i) } else { Err(format!("{}", i)) }; left += match r { Ok(x) => Ok::<i64, String>(x).unwrap(), Err(e) => Err::<i64, String>(e).unwrap_err().len() as i64 }; }
    println!("{}", left);
}
