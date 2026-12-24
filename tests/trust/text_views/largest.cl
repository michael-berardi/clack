fn main() { let s = String::from("one two"); let r; { let v: Vec<&str> = vec![&s[1..], "x"]; r = v.iter().max_by_key(|x| x.len()).copied(); } println!("{:?}", r); }
