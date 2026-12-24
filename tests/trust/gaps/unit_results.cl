#[derive(Debug)] enum E { Io(String), Bad }
impl std::fmt::Display for E { fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result { write!(f, "e") } }
struct S { n: i64 }
impl S {
    fn go(&mut self) -> Result<(), E> { self.n += 1; if self.n > 1 { Err(E::Bad) } else { Ok(()) } }
    fn all(&mut self) -> Result<(), String> { self.go().map_err(|e| e.to_string())?; self.go().map_err(|e| e.to_string()) }
}
fn gen<T, X>(r: Result<T, X>) -> Option<T> { r.ok() }
fn gen2<T, X, Y>(r: Result<T, X>, f: impl Fn(X) -> Y) -> Result<T, Y> { r.map_err(f) }
fn run(f: impl Fn() -> Result<(), E>) -> Result<(), String> { f().map_err(|e| e.to_string()) }
fn boxed(f: Box<dyn Fn() -> Result<(), E>>) -> Option<()> { f().ok() }
fn main() {
    let mut s = S { n: 0 }; println!("{:?}", s.all());
    println!("{:?}", gen(s.go())); println!("{:?}", gen2(s.go(), |e| format!("{:?}", e)));
    println!("{:?}", run(|| Ok(()))); println!("{:?}", boxed(Box::new(|| Err(E::Io("x".to_string())))));
    let v = vec![1, 2]; let r: Vec<Result<(), String>> = v.iter().map(|x| if *x > 1 { Ok(()) } else { Err(E::Bad) }).map(|r| r.map_err(|e| e.to_string())).collect(); println!("{:?}", r);
    let k: Vec<Option<()>> = v.iter().map(|x| if *x > 1 { Ok(()) } else { Err(E::Bad) }).map(|r| r.ok()).collect(); println!("{:?}", k);
    let m: Result<(), ()> = Ok(()); println!("{:?} {:?}", m.ok(), m.err());
    let q: Result<(), E> = v.iter().try_for_each(|x| if *x > 5 { Err(E::Bad) } else { Ok(()) }); println!("{:?}", q.map_err(|e| e.to_string()));
    let t = std::thread::spawn(|| { let _x = 1; }); println!("{:?}", t.join().map_err(|_| "panic".to_string()));
    let o: Option<()> = Some(()); println!("{:?} {:?}", o.ok_or("none"), o.map(|x| x)); println!("{:?}", o.unwrap_or(()));
    match s.go().map_err(|_| 1) { Ok(u) => println!("{:?}", u), Err(n) => println!("{}", n) }
    let w = s.go().map_err(move |e| e.to_string()); println!("{:?}", w);
    let z = s.go().or_else(|_| if v.len() > 1 { Ok(()) } else { Err(E::Bad) }); println!("{:?}", z.is_ok());
}
