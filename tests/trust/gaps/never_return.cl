// A function of the program that gives `!` stands where a value of any type is asked for: in an arm, an `else`, a closure, a tail or an argument.
use std::fmt::Display;

struct Stop { name: String }
impl Stop {
    fn now(&self) -> ! { panic!("stopped by {}", self.name) }
}
trait Ends { fn end(&self) -> !; }
impl Ends for Stop {
    fn end(&self) -> ! { self.now() }
}
struct Held { text: String, n: i64 }

fn die(m: &str) -> ! { panic!("{}", m) }
fn die_of<T: Display>(t: T) -> ! { die(&format!("of {}", t)) }
fn spin(n: i64) -> ! {
    let mut i = 0;
    loop {
        i += 1;
        if i > n { die("spun"); }
    }
}
fn get(n: i64) -> Result<String, String> { if n > 0 { Ok(format!("got {}", n)) } else { Err(format!("none {}", n)) } }

fn arm(n: i64) -> String { let s = match get(n) { Ok(t) => t, Err(e) => die(&e) }; s }
fn arm_first(n: i64) -> String { match get(n) { Err(e) => { die(&e) } Ok(t) => t } }
fn branch(n: i64) -> String { let a = format!("n{}", n); if n > 0 { a } else { die(&a) } }
fn closure(n: i64) -> String { get(n).unwrap_or_else(|e| die(&e)) }
fn let_else(n: i64) -> String { let Ok(s) = get(n) else { die("else") }; s }
fn number(n: i64) -> f64 { match get(n) { Ok(t) => t.len() as f64 / 2.0, Err(e) => die_of(e) } }
fn list(n: i64) -> Vec<String> { if n > 0 { vec![format!("{}", n)] } else { spin(n + 3) } }
fn held(n: i64) -> Held { match get(n) { Ok(text) => Held { text, n }, Err(name) => Stop { name }.now() } }
fn maybe(n: i64) -> Option<String> { match get(n) { Ok(t) if t.len() > 5 => Some(t), Ok(_) => None, Err(name) => { let s: Box<dyn Ends> = Box::new(Stop { name }); s.end() } } }
fn part(v: &Vec<String>, i: usize) -> &String { match v.get(i) { Some(s) => s, None => die("no part") } }
fn tail(n: i64) -> String { if n > 0 { return format!("{}", n); } die("tail") }
fn typed(n: i64) -> String { if n > 0 { return format!("{}", n); } let s: String = die("typed"); s }
fn both(s: String, n: i64) -> String { format!("{}{}", s, n) }
fn given(n: i64) -> String { if n > 0 { return both(format!("{}", n), n); } both(die("given"), n) }
fn field(n: i64) -> Held { if n > 0 { return Held { text: format!("{}", n), n }; } Held { text: die("field"), n } }
fn index_div() -> ! { let v: Vec<i64> = vec![7]; v[die("idx")] }
fn ret_index_div() -> ! { let v: Vec<i64> = vec![7]; return v[die("ret_idx")]; }
fn eager_div(n: i64) -> String { if n > 0 { format!("{}", n) } else if n == 0 { index_div() } else { ret_index_div() } }
fn chain_div(f: impl FnOnce(i64) -> Result<i64, String>) -> Result<i64, String> { match 1 { 1 => f(1).and_then(|v| Ok(v + 1)), _ => Err(String::new()) } }

fn ends(what: &str, f: fn(i64) -> String) {
    println!("{}: {}", what, f(7));
    println!("{}: {}", what, std::thread::spawn(move || f(0)).join().is_err());
}

fn main() {
    ends("arm", arm);
    ends("arm first", arm_first);
    ends("branch", branch);
    ends("closure", closure);
    ends("let else", let_else);
    ends("number", |n| format!("{}", number(n)));
    ends("list", |n| format!("{:?}", list(n)));
    ends("held", |n| { let h = held(n); format!("{} {}", h.text, h.n) });
    ends("maybe", |n| format!("{:?} {:?}", maybe(n), maybe(n + 10)));
    ends("part", |n| { let v = vec!["zero".to_string()]; part(&v, if n > 0 { 0 } else { 1 }).clone() });
    ends("tail", tail);
    ends("typed", typed);
    ends("given", given);
    ends("field", |n| { let h = field(n); format!("{} {}", h.text, h.n) });
    ends("eager", eager_div);
    println!("chain: {} {}", chain_div(|x| Ok(x + 5)).unwrap(), std::thread::spawn(|| { let _ = chain_div(|_| die("chain")); }).join().is_err());
}
