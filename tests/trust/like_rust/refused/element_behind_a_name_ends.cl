// CL4005
fn f(o: &str) -> &str { let v = vec![o.to_string()]; let k = &v[0]; *k }
fn main() { println!("{}", f("a text long enough for the heap")); }
