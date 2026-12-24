// A list pattern takes the parts of an array that get a name; the others stay in it and end with it. A guard that says no gives them back.
#[derive(Debug)]
struct A { s: String }
impl Drop for A { fn drop(&mut self) { println!("drop {}", self.s); } }
fn a(s: &str) -> A { A { s: s.to_string() } }
fn case_0() { let l = [a("p")]; let [x] = l; println!("{}", x.s); }
fn case_1() { let l = [a("p"), a("q")]; let [x, y] = l; println!("{} {}", x.s, y.s); }
fn case_2() { let l = [a("p"), a("q")]; let [x, _] = l; println!("{}", x.s); }
fn case_3() { let l = [a("p"), a("q"), a("r")]; let [x, ..] = l; println!("{}", x.s); }
fn case_4() { let l = [a("p"), a("q")]; match l { [x, y] => { drop(y); println!("{}", x.s); } } }
fn case_5() { let l = [(a("p"), 1), (a("q"), 2)]; let [(x, n), y] = l; println!("{} {} {}", x.s, n, y.0.s); }
fn case_6() { fn g([x, y]: [A; 2]) -> A { println!("in {}", y.s); x } let r = g([a("p"), a("q")]); println!("{}", r.s); }
struct W { l: [A; 2], n: i32 }
fn case_7() { let w = W { l: [a("p"), a("q")], n: 1 }; let [x, y] = w.l; println!("{} {} {}", x.s, y.s, w.n); }
fn case_8() { let l = [a("p"), a("q"), a("r")]; match l { [x, .., z] => { println!("{} {}", x.s, z.s); } } println!("end"); }
fn case_9() { let l = [a("p"), a("q"), a("r")]; let [x, rest @ ..] = l; println!("{} {}", x.s, rest.len()); }
enum E { P(A, i32), Q(A, A), N }
fn case_10() { fn f(l: [A; 2]) { match l { [x, _] if x.s == "z" => println!("z {}", x.s), [x, y] if y.s == "q" => println!("yq {} {}", x.s, y.s), [_, y] => println!("y {}", y.s) } println!("after"); } f([a("p"), a("q")]); f([a("z"), a("q")]); f([a("p"), a("r")]); }
fn case_11() { let o = (a("p"), "t".to_string()); let (x, t) = o; println!("{} {}", x.s, t); let l = [(a("q"), "u".to_string())]; let [(_, u)] = l; println!("{}", u); }
fn case_12() { let c = || { let o = Some((a("p"), 3)); match o { Some((_, n)) => n, None => 0 } }; println!("{}", c()); let l = [a("1"), a("2"), a("3")]; let [.., z] = l; drop(z); println!("end"); }
fn main() {
    println!("- 0"); case_0();
    println!("- 1"); case_1();
    println!("- 2"); case_2();
    println!("- 3"); case_3();
    println!("- 4"); case_4();
    println!("- 5"); case_5();
    println!("- 6"); case_6();
    println!("- 7"); case_7();
    println!("- 8"); case_8();
    println!("- 9"); case_9();
    println!("- 10"); case_10();
    println!("- 11"); case_11();
    println!("- 12"); case_12();
}
