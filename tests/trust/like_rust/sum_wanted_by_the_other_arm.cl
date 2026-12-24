fn f(m: Option<&str>, tokens: &[f64], messages: f64) -> f64 { let count = if m == Some("tokens") { tokens.iter().sum() } else { messages }; count * 2.0 }
fn main() { println!("{} {}", f(Some("tokens"), &[1.5, 2.0], 9.0), f(None, &[], 9.0)); }
