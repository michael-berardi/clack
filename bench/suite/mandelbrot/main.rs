fn main() {
    let n: i64 = 1000;
    let nf: f64 = 1000.0;
    let mut inside: i64 = 0;
    for py in 0..n {
        let ci = 2.0 * (py as f64) / nf - 1.0;
        for px in 0..n {
            let cr = 2.0 * (px as f64) / nf - 1.5;
            let mut zr = 0.0;
            let mut zi = 0.0;
            let mut i: i64 = 0;
            while i < 200 && zr * zr + zi * zi <= 4.0 {
                let t = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = t;
                i += 1;
            }
            if i == 200 { inside += 1; }
        }
    }
    println!("inside={}", inside);
}
