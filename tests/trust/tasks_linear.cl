// A #[linear] value is used exactly once, also by tasks and in `async` blocks. What this prints is tasks_linear.txt (test_tasks.sh).
use std::task;
use std::thread;
use std::time;

#[linear] struct Ticket { id: i64 }
fn ticket(id: i64) -> Ticket { Ticket { id: id } }
fn sold(id: i64) -> Result<Ticket, String> { if id > 0 { Ok(ticket(id)) } else { Err(String::from("none left")) } }
fn close(t: Ticket) -> i64 { let id = t.id; drop(t); id }
async fn wait() -> i64 { time::sleep_ms(1).await; 1 }
async fn close_late(t: Ticket) -> i64 { let id = close(t); wait().await; id }

async fn main() {
    // it goes to a task, and comes from one
    let t = ticket(1);
    println!("{:?}", task::spawn(async move { close(t) }).await);
    let t = ticket(2);
    let done = move || close(t);
    println!("{:?}", task::spawn(async move { done() }).await);
    match task::spawn(async move { ticket(3) }).await { Ok(t) => println!("{}", close(t)), Err(e) => println!("{}", e) }
    match thread::spawn(move || ticket(4)).join() { Ok(t) => println!("{}", close(t)), Err(e) => println!("{}", e) }
    let hs = vec![task::spawn(async { ticket(5) }), task::spawn(async { ticket(6) })];
    for h in hs { if let Ok(t) = h.await { println!("{}", close(t)); } }
    let (a, b) = join!(async { ticket(7) }, async { ticket(8) });
    println!("{} {}", close(a), close(b));

    // `?` leaves only the block, and what is not there owes nothing
    for id in vec![9, 0] {
        let r: Result<i64, String> = async { let t = sold(id)?; wait().await; Ok(close(t)) }.await;
        println!("{:?}", r);
    }
    // time limits and select!: it is used before the first place where the time can be up, or it stays outside
    println!("{:?}", task::timeout(300000, async { let t = ticket(10); let n = close(t); wait().await + n }).await);
    let t = ticket(11);
    println!("{:?}", task::timeout(300000, wait()).await);
    println!("{}", close(t));
    println!("{:?}", task::timeout(300000, close_late(ticket(12))).await);
    select! {
        n = async { let t = ticket(13); close(t) } => println!("{}", n),
        _ = time::sleep_ms(300000) => println!("late"),
    }
    let t = ticket(14);
    wait().await;
    println!("{}", close_late(t).await);
}
