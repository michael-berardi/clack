// Takes something from every file of the runtime: what an installed compiler has to bring with it.
use std::collections::HashMap;
use std::net::TcpListener;
use std::path::Path;
use std::sync::{mpsc, Arc, Mutex};
use std::time::{Duration, Instant};

fn main() {
    let start = Instant::now();
    let path = Path::new("/a").join("b");
    let count = Arc::new(Mutex::new(0));
    let (send, receive) = mpsc::channel();
    let hand = { let count = Arc::clone(&count); std::thread::spawn(move || { *count.lock().unwrap() += 1; send.send(2).unwrap(); }) };
    hand.join().unwrap();
    let port = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().port();
    let mut names: HashMap<String, usize> = HashMap::new();
    names.insert(path.display().to_string(), "ÄB".to_lowercase().chars().filter(|c| c.is_alphabetic()).count());
    let refused = std::http::send("GET", format!("http://127.0.0.1:{}/", port), "{}", "", "{}").error_kind != "";
    let gpu_ok = std::gpu::available() || !std::gpu::why_not().is_empty();
    let good = names["/a/b"] == 2 && *count.lock().unwrap() == 1 && receive.recv().unwrap() == 2 && port > 0 && refused && gpu_ok && start.elapsed() < Duration::from_secs(60);
    println!("{}", if good { "all of it" } else { "not all of it" });
}
