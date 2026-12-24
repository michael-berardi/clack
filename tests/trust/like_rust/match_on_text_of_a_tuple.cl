// clack 0.6.2 of 24 Dec 13:00 refuses this with CL6001 "this is a copy and not a reference" at `match action`; rustc accepts and prints: ab 1
// Regression: UltraVox app/src/lib.clack:244, `match` on a &str bound by a tuple pattern. The compiler of 07:30 took it.
fn main() {
    let s = "ab:down".to_string();
    let (trigger, action) = s.rsplit_once(':').unwrap_or(("", "unknown"));
    let n = match action { "down" => 1, "up" => 2, _ => 0 };
    println!("{trigger} {n}");
}
