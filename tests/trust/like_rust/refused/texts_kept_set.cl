// CL4004
fn main() { let mut o = Some(String::from("a text in an option")); let mut held: Vec<&String> = Vec::new(); match &o { Some(s) => held.push(s), None => {} } o = None; println!("{:?} {:?}", held, o); }
