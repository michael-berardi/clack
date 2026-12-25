// A name bound through a `&` given where a value of its own is wanted is copied, never shared with what it came from.
struct P { name: String, list: Vec<String> }
struct H { name: String }
fn owned(o: &Option<String>) -> String { match o { Some(s) => s, None => String::new() } }
fn first(v: &Vec<P>) -> P { for p in v { return p; } panic!("none") }
fn block(o: &Option<String>) -> String { match o { Some(s) => { let t = s; t } None => String::new() } }
fn main() {
    let mut o = Some(String::from("a"));
    let mut v: Vec<String> = Vec::new();
    let mut h = H { name: String::new() };
    let mut later = String::new();
    match &o { Some(s) => { v.push(s); h = H { name: s }; later = s; let t = s; v.push(t); } None => {} }
    let kept = owned(&o);
    let other = block(&o);
    o = Some(String::from("zz"));
    println!("{:?} {} {} {} {} {:?}", v, h.name, later, kept, other, o);
    let mut ps = vec![P { name: String::from("n"), list: vec![String::from("l")] }];
    let one = first(&ps);
    let mut names: Vec<String> = Vec::new();
    let mut lists = Vec::new();
    for P { name, list } in &ps { names.push(name); lists.push(list.clone()); }
    for p in &ps { let n = p.name.clone(); let l = p.list.clone(); names.push(n); lists.push(l); }
    ps.clear();
    println!("{} {:?} {:?} {:?}", one.name, one.list, names, lists);
}
