// A program under WASI: everything it can ask of its host.
use std::collections::HashMap;
use std::io::{self, BufRead, Read, Write};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    println!("args {:?}", args);
    println!("env {:?} {:?}", std::env::var("CLACK_SAYS"), std::env::var("CLACK_NOT_SET").is_err());
    eprintln!("this goes to stderr");
    let stdin = io::stdin();
    let mut first = String::new(); stdin.lock().read_line(&mut first).unwrap();
    let mut rest = String::new(); io::stdin().read_to_string(&mut rest).unwrap();
    println!("stdin {:?} then {} bytes", first, rest.len());
    let dir = "made/deeper"; std::fs::create_dir_all(dir).unwrap();
    std::fs::write("made/deeper/a.txt", "one\ntwo\n").unwrap();
    { let mut f = std::fs::OpenOptions::new().append(true).open("made/deeper/a.txt").unwrap(); f.write_all("drei ü\n".as_bytes()).unwrap(); }
    println!("read {:?}", std::fs::read_to_string("made/deeper/a.txt").unwrap());
    std::fs::rename("made/deeper/a.txt", "made/deeper/b.txt").unwrap();
    let mut names: Vec<String> = std::fs::read_dir("made/deeper").unwrap().map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect(); names.sort();
    println!("dir {:?} {} {}", names, std::fs::metadata("made/deeper/b.txt").unwrap().len(), std::fs::metadata("made").unwrap().is_dir());
    println!("gone {}", std::fs::read_to_string("made/deeper/a.txt").is_err());
    std::fs::remove_dir_all("made").unwrap();
    println!("removed {}", !std::path::Path::new("made").exists());
    let t = Instant::now(); std::thread::sleep(Duration::from_millis(20)); let d = t.elapsed();
    println!("clock {} {}", d >= Duration::from_millis(20) && d < Duration::from_secs(20), SystemTime::now().duration_since(UNIX_EPOCH).unwrap().as_secs() > 1_700_000_000);
    let mut m: HashMap<String, i64> = HashMap::new();
    for w in rest.split_whitespace() { *m.entry(w.to_string()).or_insert(0) += 1; }
    let mut all: Vec<(String, i64)> = m.into_iter().collect(); all.sort();
    println!("map {:?} {:.3} {:?}", all, 2f64.sqrt(), 0.1 + 0.2);
    let h: Vec<std::thread::JoinHandle<u64>> = (0..4u64).map(|i| std::thread::spawn(move || (0..1000u64).map(|x| x * i).sum())).collect();
    println!("threads {:?}", h.into_iter().map(|x| x.join().unwrap()).collect::<Vec<u64>>());
    io::stdout().flush().unwrap();
    if args.len() == 3 { std::process::exit(7); }
    let v: Vec<i32> = Vec::new(); println!("{}", v[args.len()]);
}
