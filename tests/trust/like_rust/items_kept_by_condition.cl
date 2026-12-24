fn main() { let mut a = vec![String::from("a"), String::from("b")]; let mut out = Vec::new(); for c in &mut a { if c == "b" { out.push(c); } } for c in out { c.push('!'); } println!("{:?}", a); }
