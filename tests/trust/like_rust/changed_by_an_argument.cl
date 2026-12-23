// What a method is called on is found first; working out its arguments may change where it came from.
struct P { name: String }
impl P { fn tag(&self, n: i64) -> String { format!("{} {}", self.name, n) } }
struct S { j: Json }
fn wipe(v: &mut Vec<String>) -> String { v.clear(); v.push(format!("XXXXXXXXXXXX{}", 2)); "z".to_string() }
fn wipe_p(v: &mut Vec<P>) -> i64 { v.clear(); 3 }
fn wipe_l(v: &mut Vec<Vec<String>>) -> String { v.clear(); "-".to_string() }
fn ch(j: &Json) -> String { j.remove("a"); "z".to_string() }
fn ch_s(s: &S) { s.j.remove("a"); }
fn look(s: &S) -> String { let a = s.j; ch_s(s); a.to_string() }
fn eat(a: Json, j: &Json) -> String { ch(j); a.to_string() }
fn mk() -> Json { let mut j = Json::object(); j.set("a", Json::str(format!("first value {}", 1))); j }
fn main() {
    let mut v = vec![format!("first text {}", 1)]; println!("{}", v.get(0).unwrap_or(wipe(&mut v)));
    v = vec![format!("first text {}", 1)]; println!("{}", v.last().unwrap().replace("first", wipe(&mut v)));
    let mut m: Map<String, String> = Map::new(); m.insert("a", format!("first text {}", 1)); println!("{} {}", m.get("a").unwrap_or({ m.remove("a"); "z".to_string() }), m.len());
    let mut p = vec![P { name: format!("first text {}", 1) }]; println!("{} {}", p.get(0).unwrap().tag(wipe_p(&mut p)), p.len());
    let mut l = vec![vec![format!("a{}", 1), format!("b{}", 2)]]; println!("{} {}", l.last().unwrap().join(wipe_l(&mut l)), l.len());
    let mut o = Some(3); println!("{}", o.unwrap_or({ o = None; 1 }));
    let j = mk(); let a = j.get("a"); ch(&j); println!("{} {}", a, j);
    let j = mk(); let s: String = j.get("a").as_str(); ch(&j); println!("{} {}", s, j);
    let j = mk(); println!("{} {}", j.get("a").as_str().replace("first", ch(&j)), j);
    let j = mk(); println!("{} {}", eat(j.get("a"), &j), j);
    let j = mk(); match j.get("a") { a => { ch(&j); println!("{}", a); } }
    let s = S { j: mk() }; println!("{} {}", look(&s), s.j);
    let w = vec![mk()]; let x = w[0]; ch(&x); println!("{} {}", x, w[0]); for x in w.iter() { ch(&x); } println!("{}", w[0]);
}
