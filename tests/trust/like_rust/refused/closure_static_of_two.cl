// CL4005
fn keep(r: &'static str) { std::thread::spawn(move || println!("{r}")); }
fn go(own: &str, all: &'static str) { let f: Box<dyn Fn() + '_> = Box::new(move || { keep(all); keep(own); }); f(); }
fn main() { let s = String::from("a"); go(&s, "b"); }
