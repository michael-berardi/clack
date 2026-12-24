// A part of a part, also through a tuple and in the arms of a match: what the first one was cut from is what stays lent.
fn after(s: &str) -> &str { let (_, b) = s.split_once(":").unwrap(); let pair = (b.trim(), 4); let (w, _) = pair; match w { "z" => "zed", v => &v[1..] } }
fn main() {
    let mut s = "  ab:down ".to_string();
    { let w = s.trim(); let r = &w[1..]; println!("{} {}", r, r.trim_start_matches("b")); }
    { let pair = (s.trim(), 4); let (w, _) = pair; let r = match w { v => &v[1..] }; println!("{}", r); }
    { let pair = (s.trim(), 4); let r = match pair { (w, _) => &w[2..] }; println!("{}", r); }
    { let pair = (s.trim(), 4); let (w, n) = pair; let r = match w { "z" => &w[2..], v => &v[1..] }; println!("{} {}", r, n); }
    { let (trigger, action) = s.rsplit_once(':').unwrap_or(("", "unknown")); let pair = (s.trim(), 4); let (w, _) = pair; let r = match w { "z" => "zed", v => &v[1..] }; println!("{} {} {}", r, trigger, action); }
    { let (a, _) = s.split_once(":").unwrap(); let (n, (w, _)) = (1, (s.trim(), 4)); let r = match w { v => v.trim() }; println!("{} {} {}", r, a, n); }
    { let w = s.trim(); let r = w.chars().as_str(); println!("{}", r); }
    { let v = vec![1, 2, 3]; let pair = (&v[..], 4); let (w, _) = pair; let r = match w { v => &v[1..] }; println!("{:?}", r); }
    s.push_str("more"); println!("{} {}", s, after(&s));
}
