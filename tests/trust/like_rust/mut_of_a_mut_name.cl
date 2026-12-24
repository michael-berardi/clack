struct S { n: i64 }
fn st(s: &S) -> i64 { s.n }
fn go(mut state: &mut S) -> Vec<Option<i64>> { let mut v: Vec<Option<i64>> = Vec::new(); v.push(Some(st(&state))); v.push(Some(st(&mut state))); let w = &mut state; v.push(Some(st(w))); v.push(Some(st(w))); w.n += 1; state.n += 1; v.push(Some(st(&state))); v }
fn main() { let mut s = S { n: 1 }; println!("{:?} {}", go(&mut s), s.n); }
