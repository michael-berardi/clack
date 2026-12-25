fn main() { let mut v = vec![1, 2, 3, 4]; let mut all: Vec<&mut [i32]> = Vec::new(); let (l, r) = v.split_at_mut(2); all.push(l); all.push(r); all[1][0] = 7; println!("{:?}", v); }
