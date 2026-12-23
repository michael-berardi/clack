const TOP: i64 = 7;
fn take(s: String) -> usize { s.len() }
fn kind(n: i64) -> i64 { match n { 1 => 10, 2 => unreachable!(), 3 => todo!("later {n}"), _ => 0 } }
fn add(n: &mut i64) { *n += 1; println!("in {n}"); }
fn main() {
    let name = format!("text {}", 1); let mut n = 3; let f = 1.5;
    println!("{TOP} {name} {n:>4} {f:.2} {} {name} {{n}} {0} {name:?}", n + 1);
    println!("{a} {b}", a = n * 2, b = name.len());
    println!("{} {k}", 1, k = "named");
    n += 1; add(&mut n); println!("{n}");
    let s = format!("<{name}>"); println!("{s} {}", take(name));
    let mut v: Vec<String> = Vec::new(); for i in 0..3 { v.push(format!("{i}:{TOP}")); } println!("{v:?}");
    let mut t = String::new(); t.push_str(&format!("{n}-{s}")); t.push_str(&format!("{t}+")); println!("{t}");
    assert!(n > 0, "n is {n}"); assert_eq!(n, 5, "n is {n}");
    println!("{}", kind(1));
}
