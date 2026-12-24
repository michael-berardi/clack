// `&o[a..b]` is a `&str`, so its name can be given another one.
fn f1<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let r = [o.trim_matches(|c: char| c == '1'), z][0]; r }
fn f2<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let r = [z, o.trim_matches(|c: char| c == '1')][1]; r }
fn f3<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let r = [o.trim(), z][0]; r }
fn f4<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let l = [o.trim_matches(|c: char| c == '1'), z]; l[0] }
fn f5<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let l = vec![o.trim_matches(|c: char| c == '1'), z]; l[0] }
fn f6<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = loop { let t = o.trim_matches(|c: char| c == '1'); let k = &t; if c { break *k; } }; if !c { r = z; } r }
fn f7<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = loop { let t = o.trim_matches(|c: char| c == '1'); if c { break t; } }; if !c { r = z; } r }
fn f8<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = { let t = o.trim_matches(|c: char| c == '1'); t }; if !c { r = z; } r }
fn f9<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = &o[1..]; if !c { r = z; } r }
fn f10<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = { let t = &o[1..]; t }; if !c { r = z; } r }
fn f11<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = o.trim_matches(|c: char| c == '1'); if !c { r = z; } r }
fn f12<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let mut r = { let t = o.trim(); t }; if !c { r = z; } r }
fn f13<'a>(o: &'a str, z: &'a str, c: bool) -> &'a str { let mut r = { let t = o.trim_matches(|c: char| c == '1'); t }; if !c { r = z; } r }
fn f14<'a>(o: &'a String, z: &'a str, c: bool) -> &'a str { let t = o.trim_matches(|c: char| c == '1'); let mut r = t; if !c { r = z; } r }
fn main() {
    let o = format!("{} text long enough", 1);
    println!("{}", f1(&o, "zz", true));
    println!("{}", f2(&o, "zz", true));
    println!("{}", f3(&o, "zz", true));
    println!("{}", f4(&o, "zz", true));
    println!("{}", f5(&o, "zz", true));
    println!("{}", f6(&o, "zz", true));
    println!("{}", f7(&o, "zz", true));
    println!("{}", f8(&o, "zz", true));
    println!("{}", f9(&o, "zz", true));
    println!("{}", f10(&o, "zz", true));
    println!("{}", f11(&o, "zz", true));
    println!("{}", f12(&o, "zz", true));
    println!("{}", f13(&o, "zz", true));
    println!("{}", f14(&o, "zz", true));
}
