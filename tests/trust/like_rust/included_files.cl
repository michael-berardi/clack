use std::collections::BTreeMap;
mod parts { include!("included/parts.in"); pub fn own() -> i64 { twice(4) } }
#[cfg(any())] mod gone { include!("nowhere.rs"); }
#[cfg(any())] include!("nowhere.rs");
#[cfg(all())] include!("included/more.rs");
macro_rules! mine { ($e:expr) => { $e + 1 } }
const TABLE: [i64; 3] = include!("included/table.in");
fn text() -> &'static str { include_str!("included/word.txt") }
fn main() {
    let n: i64 = include!("included/sum.in"); let t = include!("included/sum.in") * 2;
    println!("{} {} {} {:?} {}", parts::own(), n, t, TABLE, text().trim());
    let m: BTreeMap<String, i64> = made(); println!("{:?} {}", m, parts::Kind::B.name());
    include!("included/say.rs");
    println!("{} {}", file!().rsplit('/').next().unwrap(), parts::whereabouts());
}
