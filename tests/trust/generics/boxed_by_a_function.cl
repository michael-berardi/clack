trait P { fn run(&self) -> i64; }
fn bb<T: P + 'static>(p: T) -> Box<dyn P> { Box::new(p) }
fn cc(p: &dyn P) -> i64 { p.run() }
fn main() { println!("none"); }
