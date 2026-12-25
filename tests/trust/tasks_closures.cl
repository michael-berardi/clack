// Closures, chains and patterns in tasks and `async` blocks. What this prints is tasks_closures.txt (test_tasks.sh).
use std::task;
use std::task::mpsc;
use std::thread;
use std::time;

macro_rules! go { ($e:expr) => { task::spawn(async move { $e }) }; }

struct Job { name: String, parts: Vec<i64> }

async fn good(x: i64) -> Result<i64, String> {
    time::sleep_ms(1).await;
    if x > 0 { Ok(x) } else { Err(format!("no {}", x)) }
}
fn twice(f: impl Fn(i64) -> i64) -> i64 { f(1) + f(2) }
fn run(f: impl Fn() -> i64) -> i64 { f() }
async fn first_and_len(v: &mut Vec<i64>) -> i64 {
    let (a, b) = join!(async { v[0] }, async { v.len() as i64 });  // reading through a `&mut` is fine
    v.push(a);
    a * 10 + b
}
fn each(n: i64, mut f: impl FnMut(i64)) { for i in 0..n { f(i); } }

async fn main() {
    // a closure in a task: what it names goes to the task, or a copy of what it only looks at
    let base = 10;
    let names = vec![String::from("ann"), String::from("bo")];
    let len = || names.iter().map(|n| n.len() as i64).sum::<i64>();
    let h = task::spawn(async move { len() + base });
    println!("{:?} {}", h.await, names.len());
    let owned = String::from("owned");
    let show = move |x: i64| format!("{} {}", owned, x + base);
    let h = task::spawn_blocking(move || show(1));
    println!("{:?}", h.await);

    // tasks made by a closure, each with its own body
    let hs: Vec<_> = names.iter().enumerate().map(|(i, n)| { let n = n.clone(); task::spawn(async move { format!("{}{}", n, i) }) }).collect();
    for h in hs { println!("{}", h.await.unwrap()); }
    let start = |x: i64| task::spawn(async move { x * base });
    let (a, b) = (start(1), start(2));
    println!("{:?} {:?}", a.await, b.await);
    println!("{}", twice(|x| task::join(task::spawn(async move { x * 7 })).unwrap()));

    // `?` and `return` leave the innermost closure or `async` block
    let check = |x: i64| async move { let y = good(x).await?; Ok::<i64, String>(y + base) };
    println!("{:?} {:?}", check(1).await, check(-1).await);
    let v = vec![3, 4];
    let r: Result<i64, String> = async {
        let mut sum = 0;
        for x in &v { sum += async { let k = good(*x).await?; Ok(k * 2) }.await?; }
        let half = |x: i64| -> Result<i64, String> { if x % 2 == 1 { return Err(String::from("odd")); } Ok(x / 2) };
        if half(sum + 1).is_ok() { return Ok(0); }
        Ok(half(sum)?)
    }.await;
    println!("{:?}", r);
    println!("{:?}", async { let a = good(3).await?; Ok(a) }.await);
    println!("{:?}", async { let a = good(-3).await?; Ok(a) }.await);
    let all = async { vec![1, -2].iter().map(|x| if *x > 0 { Ok(*x) } else { Err(format!("bad {}", x)) }).collect::<Result<Vec<_>, _>>() }.await;
    println!("{:?}", all);
    let n = async {
        let v = loop { break 5; };
        let w = 'a: { if v > 3 { break 'a 1; } 2 };
        if w == 1 { return 10; }
        v + w
    }.await;
    println!("{}", n);

    // a time limit reaches into closures and functions that take one
    println!("{:?}", task::timeout(20, run(|| { time::sleep_ms(300000).await; 1 })).await);
    println!("{:?}", task::timeout(300000, async { let k = good(4).await?; Ok::<i64, String>(twice(|x| x + k)) }).await);
    let (x, y) = join!(async { twice(|x| x + base) }, run(|| names.len() as i64));
    println!("{} {}", x, y);

    // channels: a closure that sends, and a closure over what came
    let (tx, mut rx) = mpsc::channel::<Job>(4);
    let send = |name: &str, n: i64| {
        let (tx, job) = (tx.clone(), Job { name: String::from(name), parts: (0..n).collect() });
        task::spawn(async move { tx.send(job).await.unwrap(); })
    };
    send("one", 3).await.unwrap();
    select! {
        job = rx.recv() => println!("{:?}", job.map(|j| j.name.len() as i64 + j.parts.iter().sum::<i64>())),
        _ = time::sleep_ms(300000) => println!("late"),
    }
    send("two", 2).await.unwrap();
    if let Some(Job { name, parts: [first, .., last] }) = rx.recv().await { println!("{} {} {}", name, first, last); }
    let h = task::spawn(async move { let mut it = vec![1, 2, 3].into_iter(); let a = it.next(); (a, it.next()) });
    println!("{:?}", h.await);

    // a task that is stopped releases what its closures hold
    let words = vec![String::from("x"), String::from("y")];
    let slow = move || { time::sleep_ms(300000).await; words.len() };
    let h = task::spawn(async move { slow() });
    time::sleep_ms(10).await;
    h.abort();
    println!("{}", h.await.is_err());

    // macros and threads
    let g = go!(vec![1, 2].iter().map(|x| x + base).sum::<i64>());
    println!("{:?}", g.await);
    let hs: Vec<thread::JoinHandle<i64>> = (0..3).map(|i| thread::spawn(move || i * base)).collect();
    println!("{}", hs.into_iter().map(|h| h.join().unwrap()).sum::<i64>());
    let work = move || -> Result<i64, String> { if base > 5 { return Err(String::from("big")); } Ok(base) };
    println!("{:?}", std::thread::spawn(work).join());
    let mut seen = Vec::new();
    each(3, |i| seen.push(task::spawn(async move { i + 1 })));
    let mut sum = 0;
    for h in seen { sum += h.await.unwrap(); }
    println!("{}", sum);

    // a name of a pattern in the task is not the one outside
    let m = vec![1];
    let h = task::spawn(async move { match Some(3) { Some(m @ 1..=5) => m, _ => 0 } });
    println!("{:?} {}", h.await, m.len());
    let mut v = vec![4, 5];
    println!("{} {}", first_and_len(&mut v).await, v.len());
}
