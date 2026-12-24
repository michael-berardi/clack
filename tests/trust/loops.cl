// A loop without `break` never ends, so it fits any type; `break value` gives the loop that value.
fn found() -> Result<i64, String> { loop { return Ok(1); } }
fn counted(n: i64) -> String {
    let mut i = 0;
    loop {
        if i == n { break format!("at {}", i); }
        i += 1;
    }
}
fn narrow(n: i64) -> u32 {
    let x: u32 = loop { if n > 0 { break 7; } break 9; };
    x
}
fn list() -> Vec<String> {
    let mut v: Vec<String> = Vec::new();
    let w = loop {
        let s = "a".to_string();
        v.push(s.clone());
        if v.len() == 3 { let t = s; v.push(t); break v; }
    };
    w
}
fn nested() -> i64 {
    let mut n = 0;
    loop {
        let o = loop { n += 1; if n > 3 { break n * 2; } };
        return o;
    }
}
#[linear]
struct S {
    h: i64,
}
fn main() {
    println!("{}", found().unwrap());
    println!("{} {}", counted(3), narrow(1));
    println!("{:?} {}", list(), nested());
    let s = loop { break S { h: 5 }; };
    println!("{}", s.h);
    drop(s);
}
