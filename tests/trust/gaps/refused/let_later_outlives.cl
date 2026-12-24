// CL4005
fn main() { let r: &String; { let s = "a".to_string(); r = &s; } println!("{}", r); }
