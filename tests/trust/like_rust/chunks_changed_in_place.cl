fn main() {
    let mut v = vec![1, 2, 3, 4, 5];
    for c in v.chunks_mut(2) { c[0] = 9; }
    println!("{:?}", v);
    for (i, c) in v.chunks_mut(2).enumerate() { for x in c.iter_mut() { *x = i as i32; } }
    println!("{:?}", v);
    for (a, c) in [10, 20].iter().zip(v.chunks_exact_mut(2)) { c[1] = *a; c.swap(0, 1); }
    println!("{:?}", v);
    for c in v[1..].chunks_exact_mut(2) { c[1..].copy_from_slice(&[7]); if c[0] == 3 { break; } }
    println!("{:?}", v);
    v.chunks_mut(3).for_each(|c| c.reverse());
    v.chunks_mut(3).enumerate().for_each(|(i, c)| c[0] += i as i32 * 100);
    println!("{:?}", v);
}
