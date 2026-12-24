// A list of texts that were lent holds texts of its own here, so none of it is gone with what it came from. rustc refuses these.
fn cleared() { let mut v: Vec<Vec<String>> = vec![vec!["a long enough text".to_string()]]; let mut kept: Vec<&String> = Vec::new(); for w in &v { for s in w { kept.push(s); } } v.clear(); let z = vec!["another long text!".to_string()]; println!("{:?} {}", kept, z.len()); }
fn set() { let mut o = Some(String::from("a text in an option")); let mut held: Vec<&String> = Vec::new(); match &o { Some(s) => held.push(s), None => {} } o = None; let z = String::from("one in its place .."); println!("{:?} {:?} {}", held, o, z.len()); }
fn ended() { let mut keep: Vec<&String> = Vec::new(); { let local = vec![String::from("a text of the block")]; for s in &local { keep.push(s); } } let z = String::from("one in its place .."); println!("{:?} {}", keep, z.len()); }
fn main() { cleared(); set(); ended(); }
