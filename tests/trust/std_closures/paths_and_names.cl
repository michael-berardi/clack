use std::collections::*;
use std::ffi::*;
use std::path::*;
use std::rc::Rc;
use std::sync::*;
use std::time::Duration;
#[derive(Debug, Clone, Default, PartialEq)]
struct P {
    n: i32,
}
impl P {
    fn new(n: i32) -> P {
        P { n }
    }
    fn n(&self) -> i32 {
        self.n
    }
}
impl From<i32> for P {
    fn from(n: i32) -> P {
        P { n }
    }
}
impl std::fmt::Display for P {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "P{}", self.n)
    }
}
fn t0() {
    let v: Vec<String> = "a,b".split(',').map(ToString::to_string).collect();
    println!("{:?}", v);
}
fn t1() {
    let v: Vec<String> = ["a", "b"].iter().map(ToString::to_string).collect();
    println!("{:?}", v);
}
fn t2() {
    let v: Vec<String> = [1, 2].iter().map(ToString::to_string).collect();
    println!("{:?}", v);
}
fn t3() {
    let v: Vec<String> = [P::new(1)].iter().map(ToString::to_string).collect();
    println!("{:?}", v);
}
fn t4() {
    let v: Vec<String> = "a,b".split(',').map(ToOwned::to_owned).collect();
    println!("{:?}", v);
}
fn t5() {
    let v: Vec<String> = "a,b".split(',').map(str::to_owned).collect();
    println!("{:?}", v);
}
fn t6() {
    let v: Vec<String> = "a,b".split(',').map(String::from).collect();
    println!("{:?}", v);
}
fn t7() {
    let v: Vec<String> = "a,b".split(',').map(Into::into).collect();
    println!("{:?}", v);
}
fn t8() {
    let v: Vec<P> = [1, 2].iter().copied().map(P::from).collect();
    println!("{:?}", v);
}
fn t9() {
    let v: Vec<P> = [1, 2].into_iter().map(Into::into).collect();
    println!("{:?}", v);
}
fn t10() {
    let v: Vec<P> = [1, 2].into_iter().map(P::new).collect();
    println!("{:?}", v.iter().map(P::n).sum::<i32>());
}
fn t11() {
    let v: Vec<P> = [P::new(1)].iter().map(Clone::clone).collect();
    println!("{:?}", v);
}
fn t12() {
    let v: Vec<P> = [P::new(1)].iter().map(P::clone).collect();
    println!("{:?}", v);
}
fn t13() {
    let v = vec!["a".to_string()];
    println!("{:?}", v.iter().map(String::as_str).collect::<Vec<&str>>());
}
fn t14() {
    let v = vec!["a".to_string()];
    println!("{:?}", v.iter().map(String::len).sum::<usize>());
}
fn t15() {
    let v = vec!["a".to_string()];
    println!("{:?}", v.iter().map(AsRef::as_ref).collect::<Vec<&str>>());
}
fn t16() {
    let v = vec!["a", "b/c"];
    println!("{:?}", v.iter().map(Path::new).map(Path::to_path_buf).collect::<Vec<_>>());
}
fn t17() {
    let v = vec!["a", "b/c"];
    println!("{:?}", v.iter().map(PathBuf::from).collect::<Vec<_>>());
}
fn t18() {
    let v = vec!["a.x", "b/c.y", "d"];
    println!("{:?}", v.iter().filter_map(|p| Path::new(p).extension()).filter_map(OsStr::to_str).collect::<Vec<_>>());
}
fn t19() {
    println!("{:?}", Path::new("a/b/c.txt").parent().and_then(Path::parent).map(Path::to_path_buf));
}
fn t20() {
    println!("{:?}", Path::new("a/b/c.txt").file_name().and_then(OsStr::to_str).map(str::to_uppercase));
}
fn t21() {
    println!(
        "{:?}",
        Path::new("a/b/c.txt").components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect::<Vec<String>>().join("|")
    );
}
fn t22() {
    println!("{:?}", Path::new("a/b/c.txt").ancestors().map(Path::to_path_buf).collect::<Vec<PathBuf>>());
}
fn t23() {
    println!("{:?}", Path::new("a/b").join("c").iter().filter_map(|c| c.to_str()).rev().collect::<Vec<_>>());
}
fn t24() {
    println!("{:?}", [1u64, 2].iter().copied().map(Duration::from_secs).sum::<Duration>());
}
fn t25() {
    println!("{:?}", [1u64, 2].iter().map(|n| Duration::from_millis(*n)).max());
}
fn t26() {
    println!("{:?}", "1 2 x".split(' ').map(str::parse::<i32>).filter_map(Result::ok).collect::<Vec<_>>());
}
fn t27() {
    println!("{:?}", "1 2 x".split(' ').map(str::parse::<i32>).collect::<Result<Vec<_>, _>>().is_err());
}
fn t28() {
    println!("{:?}", " a , b ".split(',').map(str::trim).filter(|s| !s.is_empty()).map(String::from).collect::<BTreeSet<_>>());
}
fn t29() {
    println!("{:?}", vec![Some(1), None].into_iter().map(Option::unwrap_or_default).collect::<Vec<i32>>());
}
fn t30() {
    println!("{:?}", vec![vec![1, 2], vec![3]].iter().map(Vec::len).collect::<Vec<_>>());
}
fn t31() {
    println!("{:?}", vec![vec![1, 2], vec![3]].into_iter().map(Vec::into_iter).flatten().collect::<Vec<i32>>());
}
fn t32() {
    println!("{:?}", ["a", "b"].iter().map(|s| Rc::from(*s)).collect::<Vec<Rc<str>>>().len());
}
fn t33() {
    println!("{:?}", [1, 2].into_iter().map(Rc::new).map(|r| Rc::strong_count(&r)).collect::<Vec<_>>());
}
fn t34() {
    println!("{:?}", [1, 2].into_iter().map(Mutex::new).map(|m| *m.lock().unwrap() + 1).collect::<Vec<i32>>());
}
fn t35() {
    println!("{:?}", [1, 2].into_iter().map(Mutex::new).map(Mutex::into_inner).map(Result::unwrap).collect::<Vec<i32>>());
}
fn t36() {
    println!("{:?}", "abc".chars().map(|c| c.to_ascii_uppercase()).map(String::from).collect::<Vec<_>>().concat());
}
fn t37() {
    println!("{:?}", "aBc".chars().filter(char::is_ascii_uppercase).count());
}
fn t38() {
    println!("{:?}", "aBc1".chars().filter(|c| c.is_alphabetic()).flat_map(char::to_uppercase).collect::<String>());
}
fn t39() {
    println!("{:?}", "aBc1".chars().map(char::from).all(char::is_alphanumeric));
}
fn t40() {
    println!("{:?}", [3, 1, 2].iter().copied().map(i64::from).fold(i64::MIN, i64::max));
}
fn t41() {
    println!("{:?}", [3, 1, 2].iter().copied().reduce(i32::max));
}
fn t42() {
    println!("{:?}", [1.5f64, 0.5].iter().copied().fold(f64::INFINITY, f64::min));
}
fn t43() {
    let mut v = vec![1.5f64, 0.5];
    v.sort_by(f64::total_cmp);
    println!("{:?}", v);
}
fn t44() {
    let mut v = vec!["b", "A"];
    v.sort_by_key(|s| s.to_lowercase());
    println!("{:?}", v);
}
fn t45() {
    let o: Option<P> = None;
    println!("{:?}", o.unwrap_or_else(P::default));
}
fn t46() {
    let m: HashMap<String, Vec<i32>> = HashMap::new();
    println!("{:?}", m.get("a").map(Vec::len).unwrap_or(0));
}
fn t47() {
    let m: HashMap<String, Vec<i32>> = HashMap::from([("a".to_string(), vec![1, 2])]);
    println!("{:?}", m.get("a").map(Vec::as_slice).unwrap_or(&[]));
}
fn t48() {
    let m: HashMap<String, String> = HashMap::from([("a".to_string(), "x".to_string())]);
    println!("{:?}", m.get("a").map(String::as_str).unwrap_or("none"));
}
fn t49() {
    let m: HashMap<String, String> = HashMap::from([("a".to_string(), "x".to_string())]);
    println!("{:?}", m.get("a").cloned().unwrap_or_default());
}
fn t50() {
    let m: HashMap<String, String> = HashMap::from([("a".to_string(), "x".to_string())]);
    println!("{:?}", m.get("b").map(|s| s.as_str()).or_else(|| m.get("a").map(|s| s.as_str())));
}
fn t51() {
    let e: Option<&str> = Some("5");
    println!("{:?}", e.map(str::parse::<u8>).transpose());
}
fn t52() {
    let e: Option<&str> = Some("5");
    println!("{:?}", e.and_then(|s| s.parse::<u8>().ok()).ok_or_else(|| "bad".to_string()));
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 2");
    t2();
    println!("-- 3");
    t3();
    println!("-- 4");
    t4();
    println!("-- 5");
    t5();
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
    println!("-- 8");
    t8();
    println!("-- 9");
    t9();
    println!("-- 10");
    t10();
    println!("-- 11");
    t11();
    println!("-- 12");
    t12();
    println!("-- 13");
    t13();
    println!("-- 14");
    t14();
    println!("-- 15");
    t15();
    println!("-- 16");
    t16();
    println!("-- 17");
    t17();
    println!("-- 18");
    t18();
    println!("-- 19");
    t19();
    println!("-- 20");
    t20();
    println!("-- 21");
    t21();
    println!("-- 22");
    t22();
    println!("-- 23");
    t23();
    println!("-- 24");
    t24();
    println!("-- 25");
    t25();
    println!("-- 26");
    t26();
    println!("-- 27");
    t27();
    println!("-- 28");
    t28();
    println!("-- 29");
    t29();
    println!("-- 30");
    t30();
    println!("-- 31");
    t31();
    println!("-- 32");
    t32();
    println!("-- 33");
    t33();
    println!("-- 34");
    t34();
    println!("-- 35");
    t35();
    println!("-- 36");
    t36();
    println!("-- 37");
    t37();
    println!("-- 38");
    t38();
    println!("-- 39");
    t39();
    println!("-- 40");
    t40();
    println!("-- 41");
    t41();
    println!("-- 42");
    t42();
    println!("-- 43");
    t43();
    println!("-- 44");
    t44();
    println!("-- 45");
    t45();
    println!("-- 46");
    t46();
    println!("-- 47");
    t47();
    println!("-- 48");
    t48();
    println!("-- 49");
    t49();
    println!("-- 50");
    t50();
    println!("-- 51");
    t51();
    println!("-- 52");
    t52();
}
