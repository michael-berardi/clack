fn f(b: bool, t: &[f64], m: f64) -> f64 { let c = if b { m } else { t.iter().sum() }; c * 2.0 } fn main() { println!("{}", f(false, &[1.0], 2.0)); }
