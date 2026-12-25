// A copy is only left out when nothing can tell the difference. Each function here printed something else, or read freed memory, in
// a version of the compiler that left out too many. The output is in copies.txt, the same with and without --release.
struct H { v: &mut Vec<String> }
struct I { v: &mut Vec<String> }
struct W { i: I }
struct K { w: W }
struct P { name: String, n: i64 }
impl P { fn into(self, n: i64) -> String { println!("{}", n); self.name } }

fn out_of_a_block() {
    let mut v: Vec<String> = Vec::new();
    v.push(format!("abcdefgh{}", 1));
    let t = { let s = v[0]; s };
    let u = unsafe { let s = v[0]; s };
    let b = { let p = P { name: format!("field of a block {}", 1), n: 1 }; let q = p.name; q };
    v.clear(); v.push(format!("XXXXXXXX{}", 2));
    println!("{} {} {}", t, u, b);
}

fn through_a_reference_inside() {
    let mut list: Vec<String> = Vec::new();
    list.push(format!("abcdefgh{}", 1));
    let h = H { v: &mut list };
    let s = h.v[0];
    let m = match h.v.get(0) { Some(x) => x, None => "none".to_string() };
    list.clear(); list.push(format!("XXXXXXXX{}", 2));
    println!("{} {}", s, m);
}

fn cut(i: I) { i.v.clear(); i.v.push(format!("cut short {}", 1)); }
fn inside_a_parameter(w: W) { let e = w.i.v[0]; cut(w.i); println!("{}", e); }
fn argument_and_way_to_it(a: String, w: W) { w.i.v.clear(); w.i.v.push(format!("NNNNNNNN{}", 1)); println!("{}", a); }

fn show(a: String, n: i64) { println!("{} {}", a, n); }
fn new_value_while_it_is_given_away() {
    let mut s = format!("old{}", 1);
    show(s, { s = format!("new{}", 2); 1 });
    let t = (s, { s = format!("third{}", 3); 2 });
    let p = P { name: s, n: { s = format!("fourth{}", 4); 3 } };
    let mut q = P { name: format!("on itself {}", 5), n: 0 };
    println!("{} {} {} {}", t.0, p.name, p.n, s);
    println!("{}", q.into({ q = P { name: format!("another {}", 6), n: 0 }; 4 }));
    println!("{}", q.name);
}

fn names_inside_a_text() {
    let mut n: i64 = 0; let mut s = String::new();
    for i in 0..3 { s.push_str(&format!("{n} ")); n += 1; }
    let mut w: Vec<i64> = Vec::new();
    for i in 0..3 { w.push(i); s.push_str(&format!("{w:?} ")); }
    println!("{}|{}", s, n);
}

fn the_same_name_inside() {
    let mut v: Vec<i64> = Vec::new();
    v.push(100);
    for i in 0..3 { let mut v: Vec<i64> = Vec::new(); v.push(i); }
    println!("{}", v.len());
}

fn fact(n: i64) -> i64 { println!("clack_user_fact(x) \" clack_user_fact(y)"); if n < 2 { 1 } else { n * fact(n - 1) } }
fn fact__in1() -> i64 { 5 }

fn elements_that_move() {
    let mut v = vec![1, 2, 3]; v.resize(1, v[2]); println!("{:?}", v);
    let mut t = vec![format!("one {}", 1), format!("two {}", 2)]; t.resize(1, t[1]); t.resize(3, t[0]); println!("{:?}", t);
    let mut n = vec![1, 2, 3]; n.insert(0, n[2]); n.insert(1, 9); n.insert(5, 7); println!("{:?}", n);
    let mut s = vec![format!("a{}", 1), format!("b{}", 2)]; s.insert(0, s[1]); s.set(1, s[2]); println!("{:?}", s);
    let mut l = vec![1, 2, 3, 4]; let mut at = 1; l[at] = { at = 3; 8 }; println!("{:?} {}", l, at);
}

/* What is lent and goes where a text is asked for is a text of its own from there on: the list may change right after. */
struct Named { name: String, n: i64 }
fn emptied(a: String, v: &mut Vec<String>) -> String { v.clear(); a }
fn both(a: String, b: String) -> String { a + &b }
fn lent_and_then_changed() {
    let mut v = vec![format!("one {}", 1), format!("two {}", 2)];
    let a = Named { name: v.get(0).unwrap(), n: { v.push(format!("three {}", 3)); v.remove(0); 5 } }; println!("{} {}", a.name, a.n);
    let b = Named { name: if v.len() > 5 { "x".to_string() } else { match v.get(1) { Some(q) => q, None => "none".to_string() } }, n: { v[1] = "new".to_string(); 6 } }; println!("{} {}", b.name, b.n);
    let mut s = "z".to_string(); s = v.get(1).unwrap(); v[1] = "newer".to_string(); println!("{}", s);
    println!("{}", both(v.get(1).unwrap(), emptied(v[0], &mut v)));
}

/* A value of its own is asked for: the copy keeps nothing locked. */
struct Own { name: String, list: Vec<String>, n: i64 }
fn kept(a: String, v: &mut Vec<String>) -> String { v.clear(); v.push("instead".to_string()); a }
impl Own { fn change(&mut self, a: String) -> String { self.list.clear(); a } }
fn copies_that_lock_nothing() {
    let mut v = vec!["one".to_string(), "two".to_string()];
    v.push(v.get(0).unwrap());
    let mut o = Own { name: match v.get(1) { Some(q) => q, None => "none".to_string() }, list: vec![v.get(0).unwrap(), v[2]], n: { v.clear(); 2 } };
    println!("{} {:?} {} {}", o.name, o.list, o.n, v.len());
    println!("{}", o.change(o.list.get(0).unwrap()));
    v.push("three".to_string());
    println!("{} {:?}", kept(v.get(0).unwrap(), &mut v), v);
}
fn main() {
    copies_that_lock_nothing();
    out_of_a_block();
    lent_and_then_changed();
    through_a_reference_inside();
    let mut a = vec![format!("aaaaaaaa{}", 1)];
    inside_a_parameter(W { i: I { v: &mut a } });
    let k = K { w: W { i: I { v: &mut a } } };
    argument_and_way_to_it(k.w.i.v[0], k.w);
    new_value_while_it_is_given_away();
    names_inside_a_text();
    the_same_name_inside();
    println!("{} {}", fact(6), fact__in1());
    elements_that_move();
    println!("{:?} {:?} {:?}", vec!['a', '\n', '\'', '"', '\\', 'é'], 'x', "nul \0 \"q\"");
}
