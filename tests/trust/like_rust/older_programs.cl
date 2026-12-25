// What programs written before Rust's ways came to Clack say, next to a type that only the newer compiler knows: it all means what it did.
type Call = Box<dyn Fn(&str) -> usize>;
fn after(when: String) -> String { let mut s = when.to_lowercase(); if s.starts_with("every ") { s = s.slice(6, s.len()).trim(); } s }
fn inner(when: String) -> String { let mut s = when.trim().to_lowercase(); s = s.trim().slice(1, 3); s }
fn first_of(w: String) -> i64 {
    let cut = if w.contains("S") { if !w.contains("t") || w.find("S") < w.find("t") { w.find("S") } else { w.find("t") } } else { -1 };
    if cut < 0 { return -1; }
    cut * 10
}
fn other_way(w: String) -> i64 { let at = if w.is_empty() { -1 } else { w.find("S") }; at + 1 }
fn main() {
    let c: Call = Box::new(|s: &str| s.len());
    println!("{} {} {}", c("ab"), after("Every  5M "), inner(" abcd "));
    println!("{} {} {} {}", first_of("ab"), first_of("aSt"), first_of("atS"), first_of("abS"));
    std::sync::mutex_lock(0); std::sync::mutex_unlock(0);
    println!("{} {}", other_way(""), other_way("xS"));
}
