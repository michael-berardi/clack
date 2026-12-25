// CL4005
fn main() { let mut keep: Vec<&String> = Vec::new(); { let local = vec![String::from("a text of the block")]; for s in &local { keep.push(s); } } println!("{:?}", keep); }
