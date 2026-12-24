// One arm finds a text in a list, another gives a name that ends with the arm: each gives a text of its own.
struct H { v: &mut Vec<String> }
fn main() {
    let v = vec!["a".to_string()];
    let mut w = vec![match v.get(3) { Some(q) => q, None => "none".to_string() }];
    let a = if w.len() < 2 { w[0] } else { let b = w[0]; b };
    let c = if w.len() > 2 { unsafe { let b = w[0]; b } } else { w[0] };
    let d = match w.len() { 0 => w[0], 1 => { let b = w[0]; b } _ => w[1] };
    w.clear(); w.push("another".to_string());
    println!("{} {} {} {}", a, c, d, w[0]);
}
