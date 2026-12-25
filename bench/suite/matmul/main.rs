fn main() {
    let n: usize = 800;
    let mut a: Vec<f64> = Vec::with_capacity(n * n);
    let mut b: Vec<f64> = Vec::with_capacity(n * n);
    let mut c: Vec<f64> = Vec::with_capacity(n * n);
    for i in 0..n {
        for j in 0..n {
            a.push(((i + 2 * j) % 7) as f64);
            b.push(((3 * i + j) % 5) as f64);
            c.push(0.0);
        }
    }
    for i in 0..n {
        for k in 0..n {
            let aik = a[i * n + k];
            for j in 0..n {
                c[i * n + j] += aik * b[k * n + j];
            }
        }
    }
    let mut sum = 0.0;
    let mut tr = 0.0;
    for i in 0..n {
        tr += c[i * n + i];
        for j in 0..n {
            sum += c[i * n + j];
        }
    }
    println!("sum={:.1} trace={:.1}", sum, tr);
}
