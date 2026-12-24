fn main() {
    let w = vec![1.0f32, 2.0]; let row = &w[..]; let mut out = vec![0f32; 2];
    for (o, b) in out.iter_mut().zip(&w) { *o = b + w.iter().zip(row).map(|(a, c)| a * c).sum::<f32>(); } println!("{:?}", out);
    let names = vec!["a".to_string(), "b".to_string()]; let lent = &names; let mut n = vec![1, 2];
    for (x, s) in n.iter_mut().zip(lent) { *x += s.len(); } println!("{:?} {}", n, row.iter().zip(lent).map(|(a, s)| format!("{}{}", a, s)).collect::<Vec<_>>().join(" "));
    let m = &mut n; for (s, x) in lent.iter().zip(m) { *x = s.len() * 7; } println!("{:?} {:?}", n, names);
}
