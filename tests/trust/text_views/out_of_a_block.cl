struct S { t: String }
fn id(x: &str) -> &str { x }
fn kind(s: &str) -> &str { let (_, b) = s.split_once(':').unwrap_or(("", "unknown")); match b { "down" => "D", other => other } }
fn keep<'a>(s: &'a str, out: &mut Vec<&'a str>) { let (a, b) = s.split_once(':').unwrap_or(("none", s)); match a { "x" => out.push(b), n => out.push(n) } }
fn own(s: &str) -> String { let (a, b) = s.rsplit_once(':').unwrap_or((s, "")); match b { "" => a.to_string(), z if z.len() > 2 => z.to_uppercase(), z => z.to_string() + a } }
fn main() {
    let s = "ab:down".to_string();
    let (trigger, action) = s.rsplit_once(':').unwrap_or(("", "unknown"));
    let n = match action { "down" => 1, "up" => 2, _ => 0 };
    println!("{trigger} {n} {}", kind(&s));
    let k; { let t = String::from("q:left side"); k = kind(&t).to_string(); }
    println!("{} {}", k, kind("nothing"));
    let mut out = Vec::new(); keep("x:one", &mut out); keep("y:two", &mut out); keep("three", &mut out); println!("{:?}", out);
    println!("{} {} {}", own("a:bcd"), own("a:b"), own("a"));
    let s = " ab:down ".to_string(); let o = S { t: "xyz".to_string() };
    let r = { let v = s.as_str(); &v[1..] }; println!("{r}");
    let r = { let v = s.trim(); &v[1..3] }; println!("{r}");
    let p = (s.trim(), 4); let (w, _) = p; let r = { let q = w; &q[1..] }; println!("{r}");
    let r = unsafe { let v = s.trim(); &v[1..] }; println!("{} {}", r.len(), r == "b:down");
    let r = { let v = &o.t; &v[1..] }; println!("{r}");
    let r = { let v = s.trim(); { let u = &v[1..]; &u[1..] } }; println!("{r}");
    let r = { let v = s.trim(); id(&v[1..]) }; println!("{r}");
    let r = { let l: Vec<&str> = s.trim().split(":").collect(); &l[1][1..] }; println!("{r}");
}
