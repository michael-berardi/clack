mod util {
    fn helper(x: i64) -> i64 { x * 100 }
    pub fn apply(f: impl Fn(i64) -> i64, n: i64) -> i64 { let r = f(n); if r > 100 { return 100; } helper(0) + r }
    pub fn each<F: FnMut(&String)>(v: &Vec<String>, mut f: F) { for s in v { f(s); } }
}
fn with<T>(body: impl FnOnce() -> T) -> T { println!("in"); let r = body(); println!("out"); r }
fn load(read: &dyn Fn(&str) -> Result<String, String>, name: &str) -> Result<usize, String> {
    let t = read(name)?;
    Ok(t.len())
}
fn retry<F>(mut f: F, times: i64) -> Option<i64> where F: FnMut(i64) -> Option<i64> { for i in 0..times { if let Some(x) = f(i) { return Some(x); } } None }
struct Cat { dials: Vec<i64>, name: String }
impl Cat {
    fn edit(&mut self, change: impl FnOnce(&mut Vec<i64>) -> Result<(), String>) -> Result<i64, String> { change(&mut self.dials)?; Ok(self.sum()) }
    fn sum(&self) -> i64 { self.dials.iter().sum() }
    fn count(&self, pick: &dyn Fn(i64) -> bool) -> usize { self.dials.iter().filter(|d| pick(**d)).count() }
    fn make(f: impl Fn() -> i64) -> Self { Self { dials: vec![f()], name: "c".to_string() } }
}
fn double(x: i64) -> i64 { x * 2 }
fn helper(x: i64) -> i64 { x + 1 }
fn read_it(n: &str) -> Result<String, String> { if n == "no" { Err("missing".to_string()) } else { Ok(format!("file {}", n)) } }
fn outer(f: &dyn Fn(i64) -> i64) -> i64 { util::apply(f, 1) + util::apply(|x| f(x) + 1, 2) }
fn main() {
    println!("{} {} {}", util::apply(|x| x + 1, 4), util::apply(double, 90), util::apply(helper, 7));
    let mut all = Vec::new(); util::each(&vec!["a".to_string(), "b".to_string()], |s| all.push(s.clone() + "!")); println!("{:?}", all);
    let base = 3; println!("{}", with(|| base * 2));
    println!("{:?} {:?}", load(&read_it, "x"), load(&|n: &str| if n == "y" { Err("y!".to_string()) } else { read_it(n) }, "y"));
    let mut tries = 0; println!("{:?}", retry(|i| { tries += 1; if i == 2 { Some(i * 10) } else { None } }, 5)); println!("{}", tries);
    let mut c = Cat::make(|| 7);
    println!("{:?}", c.edit(|d| { d.push(5); if d.len() > 5 { return Err("full".to_string()); } Ok(()) }));
    println!("{:?} {} {}", c.edit(|_| Err("no".to_string())), c.count(&|d| d > 5), c.name);
    println!("{}", outer(&|x| x * 10));
    let f = |x: i64| x - 1; println!("{}", util::apply(f, 10)); println!("{}", util::apply(&f, 11));
}
