// A text goes to a function that can change something on the way: through a `&mut`, or a Json, where a `&` is enough.
// What was in the Json stays what it was, and a text that nobody can change is not copied for each call.
use std::Json;
fn text(c: char) -> Json { Json::str(c.to_string().repeat(90)) }
fn both() -> Json { let j = Json::object(); j.set("a", text('a')); j.set("b", text('b')); j }
fn change(j: &Json) { j.set("a", text('z')); j.set("b", text('y')); j.set("c", text('w')); }
fn whole(j: &Json, t: &String) { change(j); println!("whole {}", &t[..3]); }
fn part(j: &Json, t: &str) { change(j); println!("part {}", &t[..3]); }
fn own(j: &Json, t: String) { change(j); println!("own {}", &t[..3]); }
fn node(j: &Json, a: &Json) { change(j); println!("node {}", &a.as_str()[..3]); }
fn list(j: &Json, t: &Vec<String>) { change(j); println!("list {}", &t[0][..3]); }
fn on(j: &Json, t: &String) { whole(j, t); part(j, t); own(j, t.clone()); println!("on {}", &t[..3]); }
struct W { j: Json, s: String }
enum E { Holds { j: Json } }
fn field(w: &W, t: &String) { change(&w.j); println!("field {}", &t[..3]); }
fn case(e: &E, t: &String) { match e { E::Holds { j } => change(j) } println!("case {}", &t[..3]); }
impl W {
    fn look(&self, t: &String) { change(&self.j); println!("look {}", &t[..3]); }
    fn take(&self, t: String) { change(&self.j); println!("take {}", &t[..3]); }
    fn turn(&mut self, t: &String) { self.s = "s".repeat(80); change(&self.j); println!("turn {}", &t[..3]); }
}
// 120,000 calls with a text of two million: seconds of copying, or nothing.
struct Count { n: i64 }
fn step(c: &mut Count, t: &String, i: i64) -> i64 { if t.len() > 7 { c.n += 1; } i + 1 }
fn seen(j: &Json, t: &String, i: i64) -> i64 { if i == 5 { j.set("n", Json::int(i)); } if t.len() > 7 { i + 1 } else { i + 2 } }
fn walk(c: &mut Count, j: &Json, t: &String) { let mut i = 0; while i < 60000 { i = step(&mut *c, t, i); } while i > 0 { i -= seen(j, t, 1) - 1; } }

fn main() {
    let j = both(); whole(&j, j.get("a").as_str());
    let j = both(); whole(&j, &j.get("a").as_str());
    let j = both(); part(&j, j.get("a").as_str());
    let j = both(); part(&j, &j.get("a").as_str()[3..]);
    let j = both(); own(&j, j.get("a").as_str());
    let j = both(); let t = j.get("a").as_str(); whole(&j, &t); part(&j, t); println!("{}", &t[..3]);
    let j = both(); let v = j.get("a"); whole(&j, v.as_str()); node(&j, &v); println!("{}", &v.as_str()[..3]);
    let j = both(); node(&j, &j.get("a"));
    let j = both(); let t = j.get("a").as_str(); let r = &t; on(&j, r); on(&j, &t[1..].to_string());
    let j = both(); list(&j, &vec![j.get("a").as_str()]);
    let j = both(); match j.get("a").as_str() { t => { whole(&j, &t); part(&j, t); println!("{}", &t[..3]); } }
    let e = E::Holds { j: both() }; match &e { E::Holds { j } => case(&e, j.get("a").as_str()) }
    let w = W { j: both(), s: "s".repeat(70) }; field(&w, w.j.get("a").as_str()); field(&w, &w.s);
    let w = W { j: both(), s: "s".repeat(70) }; w.look(w.j.get("a").as_str()); w.look(&w.s);
    let w = W { j: both(), s: "s".repeat(70) }; w.take(w.j.get("a").as_str());
    let mut w = W { j: both(), s: "t".repeat(70) }; w.turn(w.j.get("a").as_str()); println!("{}", &w.s[..3]);
    let mut c = Count { n: 0 }; let long = "ab".repeat(1000000); walk(&mut c, &both(), &long); println!("{}", c.n);
}
