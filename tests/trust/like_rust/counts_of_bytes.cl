fn main() {
    let mut v: Vec<u8> = Vec::new(); let mut s: Vec<i8> = Vec::new();
    for i in 0..100003usize { v.push((i * 7 % 256) as u8); s.push((i % 200) as i8); }
    let mut all = 0; let mut low = 5usize; let mut neg: i64 = -3;
    for b in &v { all += 1; if *b < 100 { low += 1; } }
    for i in 0..v.len() { if v[i] == 7 || v[i] > 250 { neg += 1; } }
    for i in 10..v.len() - 5 { if v[i] == 7 { all += 1; } }
    let mut inner = 0; for b in s.iter() { if *b < 0 { inner += 1; } else if *b > 50 { all += 1; } }
    for b in v.clone() { if b != 0 { inner += 1; } }
    println!("{} {} {} {} {}", all, low, neg, inner, "héllo wörld".bytes().filter(|b| *b >= 128).count());
    for n in [0usize, 1, 191, 192, 193, 384, 385] { let mut c = 0; for i in 0..n { if v[i] < 200 { c += 1; } } println!("{} {} {}", n, c, v[..n].iter().filter(|x| **x < 200).count()); }
}
