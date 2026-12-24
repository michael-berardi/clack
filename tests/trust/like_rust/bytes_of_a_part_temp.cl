fn mk() -> String { " ab cd ".to_string() }
fn junk() -> Vec<String> { (0..9).map(|i| format!("junk{i}")).collect() }
fn main() { let x = mk().trim().as_bytes().first().copied(); let j = junk(); println!("{:?} {}", x, j.len());
 let y = mk().as_bytes().first().copied(); let k = junk(); println!("{:?} {}", y, k.len());
 let z = mk().trim().as_bytes().len(); println!("{}", z); let w = mk().as_bytes()[1]; println!("{}", w); let v = mk().trim().as_bytes().to_vec(); let k = junk(); println!("{:?} {}", v, k.len()); }
