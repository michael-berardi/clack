// Regression: `match` on a &str bound by a tuple pattern.
fn main() {
    let s = "ab:down".to_string();
    let (trigger, action) = s.rsplit_once(':').unwrap_or(("", "unknown"));
    let n = match action { "down" => 1, "up" => 2, _ => 0 };
    println!("{trigger} {n}");
}
