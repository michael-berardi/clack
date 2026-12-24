#[derive(Debug)] enum M { Text(String), N(i64) }
struct Up { n: i64 }
impl Iterator for Up { type Item = i64; fn next(&mut self) -> Option<i64> { if self.n > 3 { None } else { self.n += 1; Some(self.n) } } }
fn each<T, U, F: Fn(T) -> U>(v: Vec<T>, f: F) -> Vec<U> { let mut r = Vec::new(); for x in v { r.push(f(x)); } r }
struct Hold<F: Fn(i64) -> M> { f: F }
struct App { n: i64, log: Vec<String>, hooks: Vec<Box<dyn Fn(&mut Ctx) -> Result<(), String>>> }
struct Ctx { n: i64 }
impl App {
    fn run(&mut self) -> Result<i64, String> { let mut c = Ctx { n: self.n }; for h in &self.hooks { h(&mut c)?; } self.log.push(format!("ran {}", c.n)); Ok(c.n) }
    fn with(mut self, f: impl Fn(&mut Ctx) -> Result<(), String> + 'static) -> Self { self.hooks.push(Box::new(f)); self }
    fn total(&self) -> i64 { let f = |x: i64| x + self.n; let g: Box<dyn Fn(i64) -> i64 + '_> = Box::new(|x| f(x) * self.n); g(2) }
    fn bump(&mut self) { let mut go: Box<dyn FnMut(i64) + '_> = Box::new(|k| { self.n += k; self.log.push(k.to_string()); }); go(1); go(2); }
}
fn main() {
    println!("{:?}", Up { n: 0 }.map(M::N).collect::<Vec<_>>());
    println!("{:?}", each(vec!["a".to_string()], M::Text)); println!("{:?}", each(vec![1, 2], Some));
    let h = Hold { f: M::N }; println!("{:?}", (h.f)(3));
    let lim = 5;
    let mut a = App { n: 2, log: vec![], hooks: vec![] }.with(|c| { c.n *= 2; Ok(()) }).with(move |c| if c.n > lim { Err(format!("{} > {}", c.n, lim)) } else { Ok(()) });
    println!("{:?}", a.run()); a.n = 9; println!("{:?} {:?}", a.run(), a.log); println!("{}", a.total()); a.bump(); println!("{} {:?}", a.n, a.log);
    let r: Result<Vec<i64>, String> = Up { n: 0 }.map(|x| if x < 9 { Ok(x) } else { Err("big".to_string()) }).collect(); println!("{:?}", r);
    let r: Option<Vec<i64>> = Up { n: 0 }.map(|x| if x < 2 { Some(x) } else { None }).collect(); println!("{:?}", r);
    println!("{}", Up { n: 0 }.map(|x| x.to_string()).collect::<String>());
    let v: Vec<i64> = Up { n: 0 }.skip_while(|x| *x < 2).take_while(|x| *x < 4).inspect(|x| println!("see {}", x)).collect(); println!("{:?}", v);
    let mut it = Up { n: 0 }.peekable(); println!("{:?} {:?} {:?}", it.peek().map(|x| *x), it.next(), it.next_if(|x| *x == 9));
    println!("{:?} {:?}", Up { n: 0 }.step_by(2).collect::<Vec<_>>(), Up { n: 0 }.max_by_key(|x| (x - 2) * (x - 2)));
    let (a, b): (Vec<i64>, Vec<i64>) = Up { n: 0 }.partition(|x| x % 2 == 0); println!("{:?} {:?}", a, b);
}
