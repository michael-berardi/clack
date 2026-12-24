trait Say { fn say(&self) -> String; }
impl Say for str { fn say(&self) -> String { format!("str {}", self) } }
impl Say for String { fn say(&self) -> String { format!("String {}", self) } }
impl Say for [i32] { fn say(&self) -> String { format!("slice {:?}", self) } }
impl Say for Vec<i32> { fn say(&self) -> String { format!("Vec {:?}", self) } }
impl Say for [i32; 2] { fn say(&self) -> String { format!("two {:?}", self) } }
impl Say for Vec<String> { fn say(&self) -> String { format!("Strings {:?}", self) } }
impl<'a> Say for Vec<&'a str> { fn say(&self) -> String { format!("strs {:?}", self) } }
impl Say for Option<Vec<i32>> { fn say(&self) -> String { "maybe Vec".to_string() } }
impl Say for Option<[i32; 2]> { fn say(&self) -> String { "maybe two".to_string() } }
fn by<S: Say + ?Sized>(s: &S) -> String { s.say() }
struct V(String);
impl From<&str> for V { fn from(s: &str) -> V { V(format!("&str {}", s)) } }
impl From<String> for V { fn from(s: String) -> V { V(format!("String {}", s)) } }
impl From<&String> for V { fn from(s: &String) -> V { V(format!("&String {}", s)) } }
impl From<&[i32]> for V { fn from(s: &[i32]) -> V { V(format!("&[] {:?}", s)) } }
impl From<Vec<i32>> for V { fn from(s: Vec<i32>) -> V { V(format!("Vec {:?}", s)) } }
impl From<[i32; 2]> for V { fn from(s: [i32; 2]) -> V { V(format!("two {:?}", s)) } }
fn main() {
    let s = "a".to_string(); let v = vec![1, 2, 3];
    println!("{} | {} | {} | {}", by("x"), by(&s), "y".say(), s.say());
    println!("{} | {} | {}", by(&v), by(&v[1..]), by(&[7, 8]));
    println!("{} | {} | {}", v.say(), v[..1].say(), [5, 6].say());
    println!("{} | {}", by(&vec!["q".to_string()]), by(&vec!["q"]));
    println!("{} | {}", by(&Some(vec![1])), by(&Some([1, 2])));
    println!("{} | {} | {}", V::from("x").0, V::from(s.clone()).0, V::from(&s).0);
    println!("{} | {} | {}", V::from(&v[..2]).0, V::from(v.clone()).0, V::from([3, 4]).0);
    let a: V = "z".into(); let b: V = s.into(); println!("{} | {}", a.0, b.0);
}
