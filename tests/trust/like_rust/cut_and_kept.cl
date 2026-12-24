fn main() { let mut out = Vec::new(); for x in "k=v=w".splitn(2, |c| c == '=') { out.push(x); } println!("{:?}", out); }
