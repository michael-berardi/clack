// CL4005
fn ended() { let mut keep: Vec<&String> = Vec::new(); { let local = vec![String::from("a text of the block")]; for s in &local { keep.push(s); } } let z = String::from("one in its place .."); println!("{:?} {}", keep, z.len()); }
fn main() { ended(); }
