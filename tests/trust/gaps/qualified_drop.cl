// A copy made before the drop is independent; all paths release an owned value at the call.
struct Guard(i64);
impl Drop for Guard {
    fn drop(&mut self) { println!("released {}", self.0); }
}
fn main() {
    let v = std::env::args();
    let saved = v.first().unwrap().to_string();
    std::mem::drop(v);
    assert!(!saved.is_empty());
    let v = std::env::args();
    let saved = v.get(0).unwrap().clone();
    core::mem::drop(v);
    assert!(!saved.is_empty());
    let a = Guard(1);
    let b = Guard(2);
    let c = Guard(3);
    std::mem::drop(a);
    core::mem::drop(b);
    mem::drop(c);
    println!("done");
}
