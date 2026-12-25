use std::future::{pending, ready, Future}; use std::sync::mpsc; use std::time::Duration;
fn finish(cancel: impl Future<Output = Result<(), String>> + Send + 'static, mut report: impl FnMut(&str)) {
  let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).enable_all().build().unwrap(); let (tx, rx) = mpsc::channel(); let task = rt.spawn(async move { let _ = tx.send(cancel.await); });
  match rx.recv_timeout(Duration::from_millis(200)) { Ok(Ok(())) => report("done"), Ok(Err(e)) => report(&format!("failed: {e}")), Err(mpsc::RecvTimeoutError::Timeout) => { task.abort(); report("late") } Err(_) => report("gone") } rt.shutdown_background(); }
async fn pick(n: u8) -> String { let f = ready(n.to_string()); f.await }
fn main() { let mut m = Vec::new(); finish(pending(), |s| m.push(s.to_owned())); finish(ready(Err("x".to_string())), |s| m.push(s.to_owned())); finish(async { Ok(()) }, |s| m.push(s.to_owned())); println!("{:?}", m);
  let rt = tokio::runtime::Runtime::new().unwrap(); println!("{} {}", rt.block_on(pick(3)), ready(5).into_inner()); }
