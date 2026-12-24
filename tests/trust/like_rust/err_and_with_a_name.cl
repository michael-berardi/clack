#[derive(Debug)] struct E { code: i64 } fn server(e: &E) -> bool { e.code >= 500 }
fn is_big(n: i64) -> bool { n > 3 }
fn main() { let l: Result<Vec<i64>, E> = Err(E { code: 502 }); let k: Result<i64, E> = Ok(4); println!("{} {} {} {}", l.as_ref().is_err_and(server), k.as_ref().is_err_and(server), k.is_ok_and(is_big), l.is_err()); }
