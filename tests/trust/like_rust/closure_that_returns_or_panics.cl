use std::time::{Duration, Instant};
fn main() {
    let texts = vec![String::new(), "A=1\nB=2".to_string()];
    let env = |label: &str| {
        let deadline = Instant::now() + Duration::from_secs(5); let mut i = 0;
        while Instant::now() < deadline { if let Some(text) = texts.get(i).cloned() { if !text.is_empty() { return text; } } i += 1; }
        panic!("{label} never wrote");
    };
    let before = env("before");
    for (n, v) in [("A", "1"), ("B", "2")] { assert!(before.contains(&format!("{n}={v}")), "x {n}"); assert!(!before.contains(&format!("{n}{v}"))); }
    println!("{before}");
}
