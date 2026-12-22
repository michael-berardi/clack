// Changing something through a &mut that came out of a loop, a match, a literal or a variable changes the thing itself.
// The expected output (places.txt) is what rustc prints for the same source.
struct S { n: i64, name: String, o: Option<String>, w: Vec<String> }
enum E { A(String), B { s: String, k: i64 }, C(i64) }
fn app(a: &mut String) { a.push_str("!"); }
fn one(a: &mut i64) { *a += 1; }
fn mk() -> S { S { n: 1, name: String::from("x"), o: Some(String::from("o")), w: vec![String::from("w")] } }
fn rd(a: &i64) -> i64 { *a }
fn slen(a: &String) -> usize { a.len() }
fn sum(v: &Vec<&i64>) -> i64 { let mut t = 0; for x in v { t += **x; } t }
fn c_forint() { let mut v: Vec<i64> = vec![1, 2]; for x in &mut v { *x += 1; } for x in v.iter_mut() { *x *= 10; } println!("{} {}", v[0], v[1]); }
fn c_forstr() { let mut v = vec![String::from("a")]; for x in &mut v { x.push_str("b"); app(x); } println!("{}", v[0]); }
fn c_forone() { let mut v: Vec<i64> = vec![1, 2]; for x in &mut v { one(x); } println!("{} {}", v[0], v[1]); }
fn c_forvar() { let mut v = vec![String::from("a")]; { let u = &mut v; for x in u { x.push_str("b"); } } println!("{}", v[0]); }
fn f_forparam(v: &mut Vec<String>) { for x in v { x.push_str("c"); } }
fn c_forparam() { let mut v = vec![String::from("a")]; f_forparam(&mut v); println!("{}", v[0]); }
fn f_forparamint(v: &mut Vec<i64>) { for x in v.iter_mut() { *x += 4; } }
fn c_forparamint() { let mut v: Vec<i64> = vec![1]; f_forparamint(&mut v); println!("{}", v[0]); }
fn c_forfield() { let mut s = mk(); for x in &mut s.w { x.push_str("c"); } for x in s.w.iter_mut() { app(x); } println!("{}", s.w[0]); }
impl S { fn up_forself(&mut self) { for x in &mut self.w { x.push_str("c"); } for x in self.w.iter_mut() { app(x); } self.name.push_str("y"); } }
fn c_forself() { let mut s = mk(); s.up_forself(); println!("{} {}", s.w[0], s.name); }
fn c_forstruct() { let mut v = vec![mk(), mk()]; for s in &mut v { s.n += 5; s.name.push_str("z"); app(&mut s.name); one(&mut s.n); s.w.push(String::from("q")); } println!("{} {} {}", v[1].n, v[1].name, v[0].w.len()); }
fn c_forstructset() { let mut v = vec![mk()]; for s in v.iter_mut() { s.name = String::from("new"); s.w[0] = String::from("k"); } println!("{} {}", v[0].name, v[0].w[0]); }
fn c_forset() { let mut v = vec![String::from("a")]; for x in &mut v { *x = String::from("n"); } println!("{}", v[0]); }
fn c_forvecvec() { let mut v = vec![vec![1, 2], vec![3]]; for x in &mut v { x.push(9); } println!("{} {}", v[0].len(), v[1][1]); }
fn c_forarr() { let mut a = [1, 2, 3]; for x in &mut a { *x += 1; } println!("{} {}", a[0], a[2]); }
fn c_matchmut() { let mut o = Some(String::from("a")); match &mut o { Some(x) => { x.push_str("b"); app(x); }, None => {} } println!("{}", o.unwrap()); }
fn c_matchmuti() { let mut o: Option<i64> = Some(3); match &mut o { Some(x) => { one(x); }, None => {} } println!("{}", o.unwrap()); }
fn c_matchmutd() { let mut o: Option<i64> = Some(3); match &mut o { Some(x) => { *x += 1; }, None => {} } println!("{}", o.unwrap()); }
fn c_matchfield() { let mut s = mk(); match &mut s.o { Some(x) => x.push_str("b"), None => {} } println!("{}", s.o.unwrap()); }
impl S { fn up_matchself(&mut self) { match &mut self.o { Some(x) => x.push_str("b"), None => {} } } }
fn c_matchself() { let mut s = mk(); s.up_matchself(); println!("{}", s.o.unwrap()); }
fn c_matchenum() { let mut e = E::A(String::from("a")); match &mut e { E::A(x) => x.push_str("b"), E::B { s, k } => { s.push_str("c"); *k += 1; }, E::C(n) => { *n += 1; } } match e { E::A(x) => println!("{}", x), E::B { s, k } => println!("{} {}", s, k), E::C(n) => println!("{}", n) } }
fn c_matchenumb() { let mut e = E::B { s: String::from("a"), k: 1 }; match &mut e { E::A(x) => x.push_str("b"), E::B { s, k } => { s.push_str("c"); one(k); }, E::C(n) => { one(n); } } match e { E::A(x) => println!("{}", x), E::B { s, k } => println!("{} {}", s, k), E::C(n) => println!("{}", n) } }
fn f_matchparam(o: &mut Option<String>) { match o { Some(x) => x.push_str("b"), None => {} } }
fn c_matchparam() { let mut o = Some(String::from("a")); f_matchparam(&mut o); println!("{}", o.unwrap()); }
fn c_letfield() { let mut s = mk(); { let r = &mut s.name; r.push_str("1"); let q = &mut s.w; q.push(String::from("t")); q[0].push_str("7"); } println!("{} {} {}", s.name, s.w.len(), s.w[0]); }
fn c_nestedref() { let mut s = mk(); { let r = &mut s; let q = &mut r.name; q.push_str("1"); app(q); r.w[0].push_str("5"); let z = &mut r.w[0]; z.push_str("6"); } println!("{} {}", s.name, s.w[0]); }
fn c_ifexpr() { let mut a = String::from("a"); let mut b = String::from("b"); let c = 1; { let r = if c > 0 { &mut a } else { &mut b }; r.push_str("1"); } println!("{} {}", a, b); }
fn c_matchexpr() { let mut a = String::from("a"); let mut b = String::from("b"); let c = 1; { let r = match c { 1 => &mut a, _ => &mut b }; r.push_str("1"); } println!("{} {}", a, b); }
fn c_blockexpr() { let mut a = String::from("a"); { let r = { &mut a }; r.push_str("1"); } println!("{}", a); }
fn pick_ret(s: &mut S, k: i64) -> &mut String { if k > 0 { &mut s.name } else { &mut s.w[0] } }
fn c_ret() { let mut s = mk(); pick_ret(&mut s, 1).push_str("1"); pick_ret(&mut s, 0).push_str("2"); { let r = pick_ret(&mut s, 0); r.push_str("3"); } println!("{} {}", s.name, s.w[0]); }
fn c_later() { let mut a = String::from("a"); let mut b = String::from("b"); { let mut r = &mut a; r.push_str("1"); r = &mut b; r.push_str("2"); } println!("{} {}", a, b); }
fn c_optref() { let mut a = String::from("a"); { let o: Option<&mut String> = Some(&mut a); match o { Some(r) => r.push_str("1"), None => {} } } println!("{}", a); }
fn c_whilepop() { let mut a = String::from("a"); let mut b = String::from("b"); { let mut v: Vec<&mut String> = vec![&mut a, &mut b]; while v.len() > 0 { let r = v.pop().unwrap(); r.push_str("1"); } } println!("{} {}", a, b); }
fn c_closures() { let mut t: i64 = 0; for i in 0..3 { let r = &mut t; *r += i; } println!("{}", t); }
fn c_shadow() { let mut s = String::from("a"); let s2 = &mut s; s2.push_str("1"); let s3 = &mut *s2; s3.push_str("2"); app(s3); s2.push_str("3"); println!("{}", s); }
fn c_mutstrv() { let mut s = String::from("ab"); { let r = &mut s; let v = vec![r]; for x in v { x.push_str("!"); } } println!("{}", s); }
fn c_mutstrt() { let mut s = String::from("ab"); { let r = &mut s; let t = (r, 1); t.0.push_str("!"); app(t.0); } println!("{}", s); }
fn c_strel2() { let w = vec![String::from("x"), String::from("yy")]; let v = vec![&w[1], &w[0]]; for s in v { println!("{} {}", s, s.len()); } }
fn c_fieldr() { let a = mk(); let v = vec![&a.name]; let t = (&a.n, &a.name); println!("{} {} {}", v[0], t.0, t.1); }
fn pick_fnret(a: &i64) -> &i64 { a }
fn c_fnret() { let a: i64 = 4; let v = vec![pick_fnret(&a), &a]; println!("{} {}", v[0], *v[1]); }
fn pick_fnrets(a: &String) -> &String { a }
fn c_fnrets() { let a = String::from("q"); let v = vec![pick_fnrets(&a), &a]; println!("{} {}", v[0], v[1]); }
fn pick_fnretm(a: &mut i64) -> &mut i64 { a }
fn c_fnretm() { let mut a: i64 = 4; { let v = vec![pick_fnretm(&mut a)]; for x in v { one(x); } } println!("{}", a); }
fn t_strp(a: &str) -> usize { let v = vec![a, "bc"]; v[0].len() + v[1].len() }
fn c_strp() { println!("{}", t_strp("abc")); }
fn t_tupret(a: &i64, b: &String) -> i64 { let p = (a, b); *p.0 + (p.1.len() as i64) }
fn c_tupret() { let n: i64 = 2; let s = String::from("abc"); println!("{}", t_tupret(&n, &s)); }
fn c_structv() { let a = mk(); let b = mk(); let v = vec![&a, &b]; for s in &v { println!("{} {}", s.n, s.name); } }
fn t_mutstrp(a: &mut String) { let v = vec![a]; for x in v { x.push_str("?"); } }
fn c_mutstrp() { let mut s = String::from("abc"); t_mutstrp(&mut s); println!("{}", s); }
fn c_sorted() { let a: i64 = 4; let b: i64 = 2; let v = vec![&a, &b]; let m = if v[0] < v[1] { v[0] } else { v[1] }; println!("{}", m); }
fn c_shsum() { let a: i64 = 1; let b: i64 = 2; let v = vec![&a, &b]; let mut t = 0; for x in &v { t += **x; } println!("{} {}", t, v.len()); }
fn c_shvar() { let a: i64 = 1; let r = &a; let v = vec![r, r]; println!("{} {}", *v[0] + *v[1], rd(v[1])); }
fn c_shvarplus() { let a: i64 = 1; let r = &a; let v = vec![r, r]; println!("{}", v[0] + v[1]); }
fn c_shvareq() { let a: i64 = 1; let r = &a; let v = vec![r, r]; if v[0] == v[1] { println!("eq"); } }
fn c_print() { let a: i64 = 7; let r = &a; let v = vec![r]; println!("{}", v[0]); }
fn c_printt() { let a: i64 = 7; let r = &a; let t = (r, 2); println!("{} {}", t.0, *t.0 + t.1); }
fn c_strv() { let s = String::from("ab"); let r = &s; let v = vec![r]; println!("{} {}", v[0], slen(v[0])); }
fn c_strv2() { let s = String::from("ab"); let v = vec![&s]; println!("{} {}", v[0], v[0].len()); }
fn c_strm() { let mut s = String::from("ab"); { let v = vec![&mut s]; for x in v { x.push_str("!"); } } println!("{}", s); }
fn c_strm2() { let mut s = String::from("ab"); { let v = vec![&mut s]; for x in v { app(x); } } println!("{}", s); }
fn c_tupm() { let mut s = String::from("ab"); let mut n: i64 = 2; { let t = (&mut s, &mut n); app(t.0); one(t.1); } println!("{} {}", s, n); }
fn c_structs() { let a = mk(); let r = &a; let v = vec![r]; println!("{} {}", v[0].n, v[0].name); }
fn c_vv() { let mut v: Vec<i64> = vec![1]; { let w = vec![&mut v]; for x in w { x.push(4); } } println!("{}", v.len()); }
fn c_rep() { let a: i64 = 3; let r = &a; let v = vec![r; 3]; println!("{} {}", v.len(), *v[2]); }
fn c_fnarg() { let a: i64 = 3; let b: i64 = 4; println!("{}", sum(&vec![&a, &b])); }
fn c_max() { let a: i64 = 3; let b: i64 = 9; let v = vec![&a, &b]; let mut m = v[0]; for x in &v { if **x > *m { m = x; } } println!("{}", *m); }
fn c_param() { let v = vec![1, 2, 3]; let w = vec![&v[0], &v[2]]; println!("{}", *w[0] + *w[1]); }
fn c_nest() { let mut a: i64 = 1; { let t = ((&mut a, 1), 2); one((t.0).0); } println!("{}", a); }
fn c_tupstr() { let s = String::from("k"); let r = &s; let t = (r, 1); println!("{} {}", t.0, t.1); }
fn c_boolr() { let b = true; let r = &b; let v = vec![r]; if *v[0] { println!("yes"); } }
fn main() {
    print!("forint: "); c_forint();
    print!("forstr: "); c_forstr();
    print!("forone: "); c_forone();
    print!("forvar: "); c_forvar();
    print!("forparam: "); c_forparam();
    print!("forparamint: "); c_forparamint();
    print!("forfield: "); c_forfield();
    print!("forself: "); c_forself();
    print!("forstruct: "); c_forstruct();
    print!("forstructset: "); c_forstructset();
    print!("forset: "); c_forset();
    print!("forvecvec: "); c_forvecvec();
    print!("forarr: "); c_forarr();
    print!("matchmut: "); c_matchmut();
    print!("matchmuti: "); c_matchmuti();
    print!("matchmutd: "); c_matchmutd();
    print!("matchfield: "); c_matchfield();
    print!("matchself: "); c_matchself();
    print!("matchenum: "); c_matchenum();
    print!("matchenumb: "); c_matchenumb();
    print!("matchparam: "); c_matchparam();
    print!("letfield: "); c_letfield();
    print!("nestedref: "); c_nestedref();
    print!("ifexpr: "); c_ifexpr();
    print!("matchexpr: "); c_matchexpr();
    print!("blockexpr: "); c_blockexpr();
    print!("ret: "); c_ret();
    print!("later: "); c_later();
    print!("optref: "); c_optref();
    print!("whilepop: "); c_whilepop();
    print!("closures: "); c_closures();
    print!("shadow: "); c_shadow();
    print!("mutstrv: "); c_mutstrv();
    print!("mutstrt: "); c_mutstrt();
    print!("strel2: "); c_strel2();
    print!("fieldr: "); c_fieldr();
    print!("fnret: "); c_fnret();
    print!("fnrets: "); c_fnrets();
    print!("fnretm: "); c_fnretm();
    print!("strp: "); c_strp();
    print!("tupret: "); c_tupret();
    print!("structv: "); c_structv();
    print!("mutstrp: "); c_mutstrp();
    print!("sorted: "); c_sorted();
    print!("shsum: "); c_shsum();
    print!("shvar: "); c_shvar();
    print!("shvarplus: "); c_shvarplus();
    print!("shvareq: "); c_shvareq();
    print!("print: "); c_print();
    print!("printt: "); c_printt();
    print!("strv: "); c_strv();
    print!("strv2: "); c_strv2();
    print!("strm: "); c_strm();
    print!("strm2: "); c_strm2();
    print!("tupm: "); c_tupm();
    print!("structs: "); c_structs();
    print!("vv: "); c_vv();
    print!("rep: "); c_rep();
    print!("fnarg: "); c_fnarg();
    print!("max: "); c_max();
    print!("param: "); c_param();
    print!("nest: "); c_nest();
    print!("tupstr: "); c_tupstr();
    print!("boolr: "); c_boolr();
}
