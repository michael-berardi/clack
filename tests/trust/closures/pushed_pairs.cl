fn main() {
    let mut out = Vec::new(); for r in 0..2 { out.push((r, 9)); } println!("{:?}", out);
    let b = 2i64; let x = loop { if b > 1 { break Some(b); } break None; }; println!("{:?}", x);
    let mut all = Vec::new(); let y = loop { break Some(b); }; all.push(y); println!("{:?}", all);
}
