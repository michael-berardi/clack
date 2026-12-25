// `?` and `return` in an `async` block go to the end of the block, and a panic in a task ends that task only.
// What this prints is tasks_exits.txt (test_tasks.sh).
use std::task;
use std::time;
use std::sync;

#[derive(Debug, Clone)]
struct Job_Done { name: String, parts: Vec<String> }

fn number(s: &str) -> Result<i64, String> {
    match s.parse_i64() { Some(n) => Ok(n), None => Err(format!("not a number: {}", s)) }
}
async fn sum(words: Vec<String>) -> Result<i64, String> {
    let mut seen = 0;
    let all = async {
        let mut total = 0;
        for w in &words {
            let held = format!("<{}>", w);
            seen += 1;
            if held == "<stop>" { return Ok(total); }
            total += number(w)?;
        }
        Ok(total)
    }.await;
    println!("looked at {}", seen);
    let more = all?;
    Ok(more * 2)
}
async fn job(name: &str, wait: i64) -> Result<Job_Done, String> {
    let name = name.to_string();
    let done = task::timeout(wait, async {
        let parts = vec![name.clone(), "b".to_string()];
        if name == "none" { return None; }
        time::sleep_ms(60).await;
        Some(Job_Done { name: name.clone(), parts: parts })
    }).await;
    match done {
        Ok(found) => match found { Some(j) => Ok(j), None => Err("nothing to do".to_string()) },
        Err(why) => Err(why),
    }
}
async fn nested(n: i64) -> Result<String, String> {
    let r = async {
        let inner = async { if n == 1 { return Err("inner".to_string()); } Ok(format!("i{}", n)) }.await;
        let text = match inner { Ok(t) => t, Err(e) => { if n == 1 { return Err(format!("outer of {}", e)); } e } };
        let k = number("7")?;
        Ok(format!("{}{}", text, k))
    }.await;
    r
}
async fn within_a_task(words: Vec<String>) -> usize {
    let h = task::spawn(async move { let mut n = 0; for w in &words { n += number(w)?; } Ok(n) });
    match h.await { Ok(r) => match r { Ok(n) => n as usize, Err(e) => e.len() }, Err(_) => 0 }
}
async fn broken(v: Vec<i64>, m: i64) -> String {
    let held = "text that is held".to_string();
    sync::mutex_lock(m);
    let n = v[7];
    sync::mutex_unlock(m);
    format!("{}{}", held, n)
}
async fn main() {
    println!("{:?}", sum(vec!["1".to_string(), "20".to_string(), "stop".to_string(), "x".to_string()]).await);
    println!("{:?}", sum(vec!["1".to_string(), "x".to_string()]).await);
    println!("{:?}", job("a", 2000).await);
    println!("{:?}", job("none", 2000).await);
    println!("{:?}", job("late", 10).await);
    println!("{:?} {:?}", nested(1).await, nested(2).await);
    println!("{} {}", within_a_task(vec!["4".to_string(), "5".to_string()]).await, within_a_task(vec!["yy".to_string()]).await);
    for i in 0..3 {
        async { if i == 1 { return; } println!("round {}", i); }.await;
    }
    let m = sync::mutex_new();
    let h = task::spawn(broken(vec![1, 2], m));
    println!("{:?}", h.await);
    sync::mutex_lock(m);
    println!("the lock is free");
    sync::mutex_unlock(m);
    let outer = task::spawn(async move {
        let (a, b) = join!(broken(vec![3], m), async { time::sleep_ms(1).await; 5 });
        a.len() + b
    });
    println!("{:?}", outer.await);
    let mut left = 0;
    for _ in 0..40 { let h = task::spawn(async move { let t = vec!["x".to_string()]; panic!("at {}", t.len()); }); if h.await.is_err() { left += 1; } }
    println!("{} panicked", left);
}
