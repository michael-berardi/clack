use std::time::Duration;
async fn w(ms: u64) -> Result<(), String> { let never = std::future::pending::<()>(); tokio::select! { _ = never => Err("never".into()), _ = tokio::time::sleep(Duration::from_millis(ms)) => Ok(()) } }
#[tokio::main] async fn main() { println!("{:?}", w(5).await); println!("{:?}", tokio::time::timeout(Duration::from_millis(5), std::future::pending::<u8>()).await.is_err()); println!("{}", std::future::ready(4).await); }
