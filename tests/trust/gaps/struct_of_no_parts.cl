// `struct K();` is made with `K()`, also as `Self()` and where a condition took its only part away; in JSON it is an empty list.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
struct P();
struct K(#[cfg(target_os = "none")] i64);
impl K {
    fn new() -> Self {
        Self()
    }
}
fn main() {
    let _held = K::new();
    let all = vec![P(), P()];
    println!("{:?} {} {}", all[0], all.len(), all[1].clone() == P());
    let text = serde_json::to_string(&all).unwrap();
    let back: Vec<P> = serde_json::from_str(&text).unwrap();
    println!("{} {}", text, back == all);
}
