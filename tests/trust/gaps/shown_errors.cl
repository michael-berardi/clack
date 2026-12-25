use std::error::Error;
use std::fmt;
#[derive(Debug)] enum Bad { Low(i64), Text(String) }
impl fmt::Display for Bad { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { match self { Bad::Low(n) => write!(f, "low {}", n), Bad::Text(t) => write!(f, "text {:>5}", t) } } }
impl Error for Bad {}
trait Named: fmt::Display { fn name(&self) -> String { format!("<{}>", self) } }
impl Named for Bad {}
fn show(n: &dyn Named) -> String { format!("{} {}", n, n.name()) }
fn via<T: fmt::Display + ?Sized>(t: &T) -> String { format!("[{}]", t) }
fn a(n: i64) -> Result<(), Box<dyn Error>> { if n < 0 { return Err(Box::new(Bad::Low(n))); } let _x: i64 = "zz".parse()?; Ok(()) }
fn b() -> Result<(), Box<dyn Error + Send + Sync>> { Err("plain".into()) }
fn main() {
    for n in [-1, 1] { if let Err(e) = a(n) { println!("{} | {:?} | {}", e, e, e.to_string()); } }
    let e = b().unwrap_err(); println!("{e} {e:?}");
    println!("{}", show(&Bad::Text("ab".to_string())));
    let all: Vec<Box<dyn Error>> = vec![Box::new(Bad::Low(1)), Box::new(Bad::Text("q".to_string()))];
    println!("{}", all.iter().map(|e| e.to_string()).collect::<Vec<_>>().join(", "));
    println!("{}", via(&Bad::Low(2)));
    let r: &dyn Error = &Bad::Low(9); println!("{} {:?}", r, r);
}
