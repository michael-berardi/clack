use std::future::Future; fn block_on<F: Future>(f: F) -> F::Output { tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap().block_on(f) }
async fn check(home: &str, connect: &dyn Fn() -> u8) -> String { format!("{home} {}", connect()) }
fn len(s: &str) -> u8 { s.len() as u8 }
fn run(h: &str, o: &str) -> String { let o = o.to_string(); block_on(check(h, &move || len(&o))) }
fn main() { println!("{}", run("a", "xy")); let o = "xyz".to_string(); println!("{}", block_on(check("a", &|| len(&o)))); println!("{o}"); }
