#[derive(Debug, Clone)] struct Row { id: i64, name: String, tags: Vec<String>, score: f64 }
struct Store<T> { items: Vec<T>, idx: Vec<Box<dyn Fn(&T) -> bool>> }
impl<T: Clone + std::fmt::Debug> Store<T> {
    fn filter_by(&self, f: impl Fn(&T) -> bool) -> Vec<T> { self.items.iter().filter(|x| f(x)).cloned().collect() }
    fn update<F>(&mut self, f: F) where F: Fn(&mut T) { for x in self.items.iter_mut() { f(x); } }
    fn all(&self) -> Vec<T> { self.items.iter().filter(|x| self.idx.iter().all(|f| f(x))).cloned().collect() }
    fn map_to<U, F: Fn(&T) -> U>(&self, f: F) -> Vec<U> { self.items.iter().map(|x| f(x)).collect() }
    fn map_ref<U>(&self, f: &dyn Fn(&T) -> U) -> Vec<U> { self.items.iter().map(f).collect() }
}
struct Fib { a: u64, b: u64 }
impl Iterator for Fib { type Item = u64; fn next(&mut self) -> Option<Self::Item> { let r = self.a; self.a = self.b; self.b += r; Some(r) } }
fn evens() -> impl Iterator<Item = u64> { Fib { a: 0, b: 1 }.filter(|x| x % 2 == 0) }
fn limited(n: u64) -> impl Iterator<Item = u64> { Fib { a: 0, b: 1 }.take_while(move |x| *x < n) }
fn total<I: Iterator<Item = u64>>(it: I) -> u64 { it.fold(0, |a, b| a + b) }
fn once_only<R>(f: impl FnOnce() -> R) -> R { f() }
fn timed<T, E: std::fmt::Display>(label: &str, f: impl FnOnce() -> Result<T, E>) -> Option<T> { match f() { Ok(x) => { println!("{} ok", label); Some(x) } Err(e) => { println!("{} failed: {}", label, e); None } } }
fn main() {
    let rows: Vec<Row> = (1..=4).map(|i| Row { id: i, name: format!("r{}", i), tags: vec![i.to_string(); i as usize], score: i as f64 * 1.5 }).collect();
    let mut st = Store { items: rows, idx: Vec::new() };
    println!("{}", st.filter_by(|r| r.score > 2.0).len());
    st.update(|r| { r.score += 1.0; r.tags.retain(|t| t != "2"); });
    st.idx.push(Box::new(|r| r.id > 1)); let max = 4.6; st.idx.push(Box::new(move |r| r.score < max));
    println!("{:?}", st.all().iter().map(|r| (r.id, r.tags.len())).collect::<Vec<_>>());
    println!("{:?} {:?}", st.map_to(|r| r.name.len()), st.map_ref(&|r| r.name.to_uppercase()));
    println!("{:?} {}", evens().take(5).collect::<Vec<_>>(), total(limited(50)));
    println!("{:?}", limited(30).skip(3).step_by(2).map(|x| x * 10).collect::<Vec<_>>());
    println!("{:?}", evens().skip_while(|x| *x < 10).next());
    let owned = String::from("own"); println!("{}", once_only(move || owned + "ed"));
    let mut log = Vec::new(); let r = once_only(|| { log.push(1); log.len() }); println!("{} {:?}", r, log);
    println!("{:?}", timed("a", || "12".parse::<i64>())); println!("{:?}", timed("b", || "x".parse::<i64>()));
    let mut fs: Vec<Box<dyn FnOnce() -> String>> = vec![Box::new(|| "a".to_string())]; let z = "zz".to_string(); fs.push(Box::new(move || z)); for f in fs { println!("{}", f()); }
    let best = st.items.iter().max_by(|a, b| a.score.partial_cmp(&b.score).unwrap()).map(|r| r.id); println!("{:?}", best);
    for (i, x) in limited(6).enumerate() { print!("{}:{} ", i, x); } println!();
    let mut it = limited(100); let first: Vec<u64> = it.by_ref().take(3).collect(); println!("{:?} {:?}", first, it.next());
    println!("{:?}", limited(4).flat_map(|x| vec![x; x as usize]).collect::<Vec<_>>());
    println!("{:?} {:?}", limited(9).reduce(|a, b| a * 2 + b), limited(50).map_while(|x| if x < 9 { Some(x + 1) } else { None }).collect::<Vec<_>>());
    println!("{:?} {:?}", limited(9).max_by(|a, b| (a % 5).cmp(&(b % 5))), limited(9).skip(1).min_by(|a, b| (a % 5).cmp(&(b % 5))));
}
