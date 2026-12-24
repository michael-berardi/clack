fn b<'a>(o: &(usize, &'a str)) -> &'a str { o.1 }
fn mk(s: &str) -> Vec<&str> { let mut v: Vec<&str> = s.split(' ').map(|x| x.trim()).collect(); v }
fn main() { let s = String::from("one two"); let r; { let v = mk(&s); let p = (1, v[0]); r = b(&p); } println!("{r}"); }
