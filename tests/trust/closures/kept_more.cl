struct S { n: i64, name: String, subs: Vec<Box<dyn Fn(i64) -> String>> }
impl S {
    fn a(&self) -> impl Fn(i64) -> i64 + '_ { move |x| x + self.n }
    fn b(&mut self) { let pre = self.name.clone(); self.subs.push(Box::new(move |x| format!("{pre}{x:>3}"))); }
    fn c(&self) -> Vec<String> { self.subs.iter().map(|f| f(self.n)).collect() }
}
fn two(f: &dyn Fn(i64) -> i64, n: i64) -> i64 { if n == 0 { 0 } else { f(n) + two(f, n - 1) } }
fn nest(n: i64) -> Box<dyn Fn() -> Box<dyn Fn() -> i64>> { Box::new(move || Box::new(move || n * 2)) }
fn pair() -> (Box<dyn Fn(i64) -> i64>, Box<dyn Fn(&str) -> String>) { (Box::new(|x| x), Box::new(|s: &str| s.to_string() + "!")) }
type Handler = Box<dyn Fn(&str, &[i64]) -> Option<i64>>;
enum Act { Run(Handler), Skip }
fn main() {
    let mut n = 0; let mut f: Box<dyn FnMut()> = Box::new(|| n += 1); f(); f(); drop(f); println!("{}", n);
    let mut s = S { n: 4, name: "z".to_string(), subs: vec![] }; println!("{}", s.a()(3)); s.b(); s.b(); println!("{:?}", s.c());
    let k = 3; println!("{}", two(&|x| x * k, 4)); println!("{}", nest(4)()());
    let acts = vec![Act::Run(Box::new(|s, v| v.iter().position(|x| *x == s.len() as i64).map(|i| i as i64))), Act::Skip];
    for a in &acts { match a { Act::Run(h) => println!("{:?} {:?}", h("ab", &[1, 2]), h("abc", &[1])), Act::Skip => println!("skip") } }
    let mut st: Vec<String> = Vec::new(); let mut add = |x: &str| st.push(x.to_uppercase()); add("a"); add("b"); println!("{:?}", st);
    let fs: [fn(f64) -> f64; 2] = [f64::sqrt, |x| x / 2.0]; for f in fs.iter() { println!("{}", f(16.0)); }
    let ff = { let y = String::from("cap"); move |n: usize| y[..n].to_string() }; let gg: Box<dyn Fn(usize) -> String> = Box::new(ff); println!("{}", gg(2));
    let (p, q) = pair(); println!("{} {}", p(9), q("hey"));
    let mut fns: Vec<(String, Box<dyn Fn() -> i64>)> = Vec::new(); for i in 0..3 { fns.push((format!("f{i}"), Box::new(move || i * i))); }
    for (name, f) in fns.iter() { println!("{name} {}", f()); }
    fns.sort_by_key(|(_, f)| -f()); println!("{}", fns[0].0);
}
