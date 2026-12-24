// powi multiplies, by squares, and does not go through pow, which may give another last bit. Counted is what differs.
fn main() {
    let one = std::env::args().count() as f64;
    let mut m = [0; 4];
    for i in 0..100000 { let x = (i as f64 * 0.000713 + 0.0131 * one).sin(); if x.powi(2) != x * x { m[0] += 1; } if x.powi(3) != x * x * x { m[1] += 1; } if x.powi(-2) != 1.0 / (x * x) { m[2] += 1; } if x.powi(0) != 1.0 { m[3] += 1; } }
    println!("{:?} {} {} {}", m, 2f64.powi(-3), 2f64.powi(1023), 1.5f32.powi(5));
}
