// CL4005
use std::future::Future; fn block_on<F: Future>(f: F) -> F::Output { tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap().block_on(f) }
async fn check(home: &str, connect: &dyn Fn() -> u8) -> String { format!("{home} {}", connect()) }
fn len(s: &str) -> u8 { s.len() as u8 }
fn made() -> impl Future<Output = String> { let o = "xy".to_string(); check("a", &|| len(&o)) }
fn main() { println!("{}", block_on(made())); }
