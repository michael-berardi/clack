// CL4004
fn set() { let mut o = Some(String::from("a text in an option")); let mut held: Vec<&String> = Vec::new(); match &o { Some(s) => held.push(s), None => {} } o = None; let z = String::from("one in its place .."); println!("{:?} {:?} {}", held, o, z.len()); }
fn main() { set(); }
