// An arm of join! or select! changes what a &mut of the function refers to.
async fn f(x: &mut Option<i64>) { let (a, b) = tokio::join!(async { if let Some(p) = x { *p = 9; } 1 }, async { 2 }); println!("{}", a + b); }
async fn g(x: &mut Vec<String>) { let (a, b) = tokio::join!(async { for s in x.iter_mut() { s.push('!'); } x.push("new".into()); x.len() }, async { tokio::task::yield_now().await; 2 }); println!("{}", a + b); }
async fn h(x: &mut Option<String>) { tokio::select! { n = async { if let Some(s) = x { s.push('?'); } 1 } => println!("{}", n), _ = tokio::time::sleep(std::time::Duration::from_secs(5)) => {} } }
#[tokio::main]
async fn main() { let mut a = Some(1); f(&mut a).await; println!("{:?}", a); let mut v = vec!["a".to_string()]; g(&mut v).await; println!("{:?}", v); let mut s = Some("s".to_string()); h(&mut s).await; println!("{:?}", s); }
