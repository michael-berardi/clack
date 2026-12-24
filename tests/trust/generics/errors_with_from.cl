use std::fmt;
use std::error::Error;
#[derive(Debug)]
enum AppErr { Parse(String), Neg(i64) }
impl fmt::Display for AppErr { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { match self { AppErr::Parse(s) => write!(f, "parse {}", s), AppErr::Neg(n) => write!(f, "neg {}", n) } } }
impl std::error::Error for AppErr {}
struct Low { s: String }
impl From<Low> for AppErr { fn from(l: Low) -> Self { AppErr::Parse(l.s) } }
impl From<String> for AppErr { fn from(s: String) -> Self { AppErr::Parse(s) } }
fn low(n: i64) -> Result<i64, Low> { if n == 0 { Err(Low { s: "zero".to_string() }) } else { Ok(n) } }
fn strs(n: i64) -> Result<i64, String> { if n == 7 { Err("seven".to_string()) } else { Ok(n) } }
fn mid(n: i64) -> Result<i64, AppErr> { let a = low(n)?; let b = strs(a)?; if b < 0 { return Err(AppErr::Neg(b)); } Ok(b * 2) }
fn top(n: i64) -> Result<String, Box<dyn Error>> { let v = mid(n)?; if v > 100 { return Err("too big".into()); } Ok(format!("v{}", v)) }
fn main() {
    for n in [1, 0, 7, -3, 60] {
        match mid(n) { Ok(v) => println!("ok {}", v), Err(e) => println!("err {} {:?}", e, e) }
        match top(n) { Ok(v) => println!("ok {}", v), Err(e) => println!("top err {}", e) }
    }
}
