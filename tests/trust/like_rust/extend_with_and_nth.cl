fn main() {
    let mut files: Vec<(u64, String, i64)> = vec![]; files.extend(["a", "bb"].iter().filter_map(|n| { let l = n.len() as u64; if l > 0 { Some((l, n.to_string(), 3)) } else { None } })); println!("{:?}", files);
    let line = "one two  three"; let mut parts = line.splitn(2, ' '); println!("{:?}", parts.nth(1).unwrap_or("").trim()); let args = vec![vec![1u8, 2], vec![3]]; let c: Vec<Vec<u8>> = args.iter().map(|a| a.to_vec()).collect(); println!("{:?}", c);
}
