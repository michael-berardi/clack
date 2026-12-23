fn eval_a(i: usize, j: usize) -> f64 {
    let ij = i + j;
    1.0 / ((ij * (ij + 1) / 2 + i + 1) as f64)
}

fn mul_av(v: &Vec<f64>, out: &mut Vec<f64>, n: usize) {
    for i in 0..n {
        let mut sum = 0.0;
        for j in 0..n {
            sum += eval_a(i, j) * v[j];
        }
        out[i] = sum;
    }
}

fn mul_atv(v: &Vec<f64>, out: &mut Vec<f64>, n: usize) {
    for i in 0..n {
        let mut sum = 0.0;
        for j in 0..n {
            sum += eval_a(j, i) * v[j];
        }
        out[i] = sum;
    }
}

fn mul_atav(v: &Vec<f64>, out: &mut Vec<f64>, tmp: &mut Vec<f64>, n: usize) {
    mul_av(v, tmp, n);
    mul_atv(tmp, out, n);
}

fn main() {
    let n: usize = 3000;
    let mut u: Vec<f64> = Vec::new();
    let mut v: Vec<f64> = Vec::new();
    let mut tmp: Vec<f64> = Vec::new();
    for _ in 0..n {
        u.push(1.0);
        v.push(0.0);
        tmp.push(0.0);
    }
    for _ in 0..10 {
        mul_atav(&u, &mut v, &mut tmp, n);
        mul_atav(&v, &mut u, &mut tmp, n);
    }
    let mut vbv = 0.0;
    let mut vv = 0.0;
    for i in 0..n {
        vbv += u[i] * v[i];
        vv += v[i] * v[i];
    }
    println!("{:.9}", (vbv / vv).sqrt());
}
