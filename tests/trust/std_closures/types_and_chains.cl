use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet, VecDeque};
use std::path::{Path, PathBuf};
use std::time::Duration;
fn hm() -> HashMap<String, i32> {
    let mut h = HashMap::new();
    h.insert("a".to_string(), 1);
    h.insert("b".to_string(), 2);
    h
}
fn bm() -> BTreeMap<String, i32> {
    let mut h = BTreeMap::new();
    h.insert("b".to_string(), 2);
    h.insert("a".to_string(), 1);
    h.insert("c".to_string(), 3);
    h
}
fn hs() -> HashSet<i32> {
    let mut h = HashSet::new();
    h.insert(3);
    h.insert(1);
    h
}
fn bs() -> BTreeSet<i32> {
    let mut h = BTreeSet::new();
    h.insert(3);
    h.insert(1);
    h.insert(2);
    h
}
fn vd() -> VecDeque<i32> {
    let mut h = VecDeque::new();
    h.push_back(3);
    h.push_back(1);
    h.push_front(2);
    h
}
fn t0() {
    let h = hm();
    println!("{}", h.values().sum::<i32>());
}
fn t1() {
    let h = hm();
    println!("{}", h.values().map(|v| v * 2).sum::<i32>());
}
fn t2() {
    let h = hm();
    println!("{}", h.values().copied().sum::<i32>());
}
fn t3() {
    let h = hm();
    println!("{:?}", h.values().copied().max());
}
fn t4() {
    let h = hm();
    println!("{:?}", h.values().max());
}
fn t5() {
    let h = hm();
    println!("{:?}", h.keys().max());
}
fn t6() {
    let h = hm();
    let mut k: Vec<String> = h.keys().cloned().collect();
    k.sort();
    println!("{:?}", k);
}
fn t7() {
    let h = hm();
    let mut k: Vec<&String> = h.keys().collect();
    k.sort();
    println!("{:?}", k);
}
fn t8() {
    let h = hm();
    let mut k: Vec<_> = h.iter().collect();
    k.sort();
    println!("{:?}", k);
}
fn t9() {
    let h = hm();
    println!("{:?}", h.iter().max_by_key(|(_, v)| **v));
}
fn t10() {
    let h = hm();
    println!("{:?}", h.iter().min_by_key(|(_, v)| **v).map(|(k, _)| k.clone()));
}
fn t11() {
    let h = hm();
    println!("{:?}", h.iter().max_by(|a, b| a.1.cmp(b.1)).unwrap().0);
}
fn t12() {
    let h = hm();
    println!("{}", h.iter().filter(|(k, v)| k.as_str() == "a" && **v == 1).count());
}
fn t13() {
    let h = hm();
    println!("{}", h.iter().any(|(_, &v)| v == 2));
}
fn t14() {
    let h = hm();
    println!("{}", h.iter().all(|(k, v)| k.len() == 1 && *v > 0));
}
fn t15() {
    let h = hm();
    println!("{:?}", h.iter().find(|(_, v)| **v == 2));
}
fn t16() {
    let h = hm();
    println!("{:?}", h.iter().fold(0, |a, (_, v)| a + v));
}
fn t17() {
    let h = hm();
    let b: BTreeMap<i32, String> = h.iter().map(|(k, v)| (*v, k.clone())).collect();
    println!("{:?}", b);
}
fn t18() {
    let h = hm();
    let b: BTreeMap<_, _> = h.into_iter().collect();
    println!("{:?}", b);
}
fn t19() {
    let h = hm();
    let b: HashMap<String, i32> = h.into_iter().filter(|(_, v)| *v > 1).collect();
    println!("{:?}", b);
}
fn t20() {
    let mut h = hm();
    h.retain(|_, v| *v > 1);
    println!("{:?}", h);
}
fn t21() {
    let mut h = hm();
    for (_, v) in h.iter_mut() {
        *v += 1;
    }
    println!("{}", h["a"]);
}
fn t22() {
    let mut h = hm();
    for v in h.values_mut() {
        *v *= 3;
    }
    println!("{}", h["b"]);
}
fn t23() {
    let mut h = hm();
    h.iter_mut().for_each(|(_, v)| *v += 10);
    println!("{}", h["b"]);
}
fn t24() {
    let mut h = hm();
    h.values_mut().for_each(|v| *v += 10);
    println!("{}", h["b"]);
}
fn t25() {
    let mut h = hm();
    if let Some(x) = h.get_mut("a") {
        *x += 5;
    }
    println!("{:?}", h.get("a").map(|x| x * 2));
}
fn t26() {
    let h = hm();
    println!("{:?}", h.get("z").copied().unwrap_or(9));
}
fn t27() {
    let h = hm();
    println!("{:?}", h.get("a").cloned().unwrap_or_default());
}
fn t28() {
    let h = hm();
    println!("{:?}", h.get("z").is_none());
}
fn t29() {
    let mut h: HashMap<String, Vec<i32>> = HashMap::new();
    h.entry("x".into()).or_insert_with(Vec::new).push(1);
    h.entry("x".into()).or_default().push(2);
    println!("{:?}", h);
}
fn t30() {
    let mut h: HashMap<&str, i32> = HashMap::new();
    for w in "a b a".split_whitespace() {
        *h.entry(w).or_insert(0) += 1;
    }
    println!("{:?}", h.get("a"));
}
fn t31() {
    let mut h: HashMap<char, usize> = HashMap::new();
    for c in "hello".chars() {
        *h.entry(c).or_default() += 1;
    }
    let mut v: Vec<(char, usize)> = h.into_iter().collect();
    v.sort_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(&b.0)));
    println!("{:?}", v);
}
fn t32() {
    let mut h = hm();
    h.entry("a".to_string()).and_modify(|v| *v += 1).or_insert(7);
    println!("{}", h["a"]);
}
fn t33() {
    let mut h = hm();
    h.extend(vec![("q".to_string(), 9)]);
    println!("{}", h.len());
}
fn t34() {
    let mut h = hm();
    h.extend(bm().into_iter().map(|(k, v)| (k + "!", v)));
    println!("{}", h.len());
}
fn t35() {
    let h: HashMap<_, _> = [("a", 1), ("b", 2)].into_iter().collect();
    println!("{}", h["b"]);
}
fn t36() {
    let h = HashMap::from([("a", 1), ("b", 2)]);
    println!("{}", h.values().sum::<i32>());
}
fn t37() {
    let h: HashMap<String, usize> = vec!["aa", "b"].into_iter().map(|s| (s.to_string(), s.len())).collect();
    println!("{:?}", h.get("aa"));
}
fn t38() {
    let h: HashMap<usize, &str> = ["x", "y"].iter().enumerate().map(|(i, s)| (i, *s)).collect();
    println!("{:?}", h.get(&1));
}
fn t39() {
    let k = vec!["a", "b"];
    let v = vec![1, 2];
    let h: HashMap<_, _> = k.iter().zip(v.iter()).collect();
    println!("{:?}", h.get(&"a"));
}
fn t40() {
    let k = vec!["a", "b"];
    let v = vec![1, 2];
    let h: BTreeMap<_, _> = k.into_iter().zip(v).collect();
    println!("{:?}", h);
}
fn t41() {
    let b = bm();
    println!("{:?}", b.iter().rev().collect::<Vec<_>>());
}
fn t42() {
    let b = bm();
    println!("{:?}", b.keys().rev().cloned().collect::<Vec<String>>());
}
fn t43() {
    let b = bm();
    println!("{:?} {:?}", b.iter().next(), b.iter().next_back());
}
fn t44() {
    let b = bm();
    println!("{:?} {:?}", b.first_key_value(), b.last_key_value());
}
fn t45() {
    let b = bm();
    println!("{:?}", b.range("b".to_string()..).map(|(k, v)| format!("{}{}", k, v)).collect::<Vec<_>>());
}
fn t46() {
    let b = bm();
    println!("{:?}", b.iter().map(|(k, v)| format!("{k}={v}")).collect::<Vec<_>>().join("&"));
}
fn t47() {
    let b = bm();
    println!("{:?}", b.iter().skip(1).take(1).collect::<Vec<_>>());
}
fn t48() {
    let b = bm();
    println!("{:?}", b.values().zip(b.keys()).map(|(v, k)| (k.len(), *v)).collect::<Vec<_>>());
}
fn t49() {
    let b = bm();
    let (x, y): (Vec<&String>, Vec<i32>) = b.iter().map(|(k, v)| (k, *v)).unzip();
    println!("{:?} {:?}", x, y);
}
fn t50() {
    let b = bm();
    let (x, y): (Vec<(String, i32)>, Vec<(String, i32)>) = b.into_iter().partition(|(_, v)| *v > 1);
    println!("{:?} {:?}", x, y);
}
fn t51() {
    let b = bm();
    for (i, (k, v)) in b.iter().enumerate() {
        print!("{i}{k}{v} ");
    }
}
fn t52() {
    let b = bm();
    for (k, v) in b.iter().filter(|(_, v)| **v != 2) {
        print!("{k}{v} ");
    }
}
fn t53() {
    let b = bm();
    println!("{:?}", b.iter().flat_map(|(k, v)| vec![k.clone(); *v as usize]).collect::<Vec<String>>());
}
fn t54() {
    let b = bm();
    println!("{:?}", b.into_values().collect::<Vec<i32>>());
}
fn t55() {
    let b = bm();
    println!("{:?}", b.into_keys().map(|k| k + "x").collect::<Vec<String>>());
}
fn t56() {
    let s = hs();
    let mut v: Vec<i32> = s.iter().map(|x| x * 2).collect();
    v.sort_unstable_by(|a, b| b.cmp(a));
    println!("{:?}", v);
}
fn t57() {
    let s = hs();
    let mut v: Vec<_> = s.into_iter().collect();
    v.sort();
    println!("{:?}", v);
}
fn t58() {
    let s = hs();
    println!("{}", s.iter().sum::<i32>());
}
fn t59() {
    let s = hs();
    println!("{:?}", s.iter().copied().filter(|x| *x > 1).collect::<Vec<i32>>());
}
fn t60() {
    let a = hs();
    let b: HashSet<i32> = [3, 4].into_iter().collect();
    println!("{:?}", a.intersection(&b).copied().collect::<Vec<_>>());
}
fn t61() {
    let a = bs();
    let b: BTreeSet<i32> = [3, 4].into();
    println!("{:?} {:?}", a.union(&b).collect::<Vec<_>>(), a.difference(&b).cloned().collect::<BTreeSet<_>>());
}
fn t62() {
    let a = bs();
    println!("{:?}", a.iter().rev().map(|x| x.to_string()).collect::<Vec<_>>().join(","));
}
fn t63() {
    let a = bs();
    println!("{:?}", a.range(2..).copied().collect::<Vec<i32>>());
}
fn t64() {
    let mut a = bs();
    a.retain(|x| x % 2 == 1);
    println!("{:?}", a);
}
fn t65() {
    let q = vd();
    println!("{:?}", q.iter().map(|x| x + 1).collect::<VecDeque<_>>());
}
fn t66() {
    let q = vd();
    println!("{:?} {:?}", q.iter().max(), q.iter().position(|x| *x == 3));
}
fn t67() {
    let q = vd();
    println!("{:?}", q.iter().rev().copied().collect::<Vec<i32>>());
}
fn t68() {
    let q = vd();
    println!("{:?}", q.into_iter().map(|x| x * x).collect::<Vec<i32>>());
}
fn t69() {
    let mut q = vd();
    for x in q.iter_mut() {
        *x += 1;
    }
    println!("{:?}", q);
}
fn t70() {
    let mut q = vd();
    q.retain(|x| *x != 3);
    println!("{:?}", q);
}
fn t71() {
    let mut q = vd();
    q.extend([7, 8]);
    println!("{:?} {:?}", q.front().map(|x| x + 1), q.back());
}
fn t72() {
    let mut q = vd();
    while let Some(x) = q.pop_front() {
        if x == 3 {
            q.push_back(0);
        }
        print!("{} ", x);
    }
}
fn t73() {
    let mut q = vd();
    let v: Vec<i32> = q.drain(..).collect();
    println!("{:?} {}", v, q.is_empty());
}
fn t74() {
    let p = Path::new("/a/b/c.txt");
    println!("{:?}", p.components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect::<Vec<_>>());
}
fn t75() {
    let p = Path::new("/a/b/c.txt");
    println!("{:?}", p.iter().map(|c| c.to_str().unwrap().to_string()).collect::<Vec<_>>());
}
fn t76() {
    let p = Path::new("/a/b/c.txt");
    println!("{:?}", p.ancestors().map(|a| a.display().to_string()).collect::<Vec<_>>());
}
fn t77() {
    let p = Path::new("/a/b/c.txt");
    println!("{:?}", Some(p).and_then(Path::parent));
}
fn t78() {
    let p = PathBuf::from("/a/b/c.txt");
    println!("{:?}", p.parent().and_then(Path::file_name).and_then(|n| n.to_str()).map(str::to_uppercase));
}
fn t79() {
    let p = PathBuf::from("/a/b/c.txt");
    println!("{:?}", p.extension().and_then(|e| e.to_str()) == Some("txt"));
}
fn t80() {
    let p = PathBuf::from("/a/b/c.txt");
    println!("{:?}", p.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default());
}
fn t81() {
    let v: Vec<PathBuf> = ["a", "b"].iter().map(PathBuf::from).collect();
    println!("{:?}", v);
}
fn t82() {
    let v: PathBuf = ["a", "b"].iter().collect();
    println!("{:?}", v);
}
fn t83() {
    let v: Vec<PathBuf> = ["a.rs", "b.c"].iter().map(PathBuf::from).filter(|p| p.extension().map_or(false, |e| e == "rs")).collect();
    println!("{:?}", v);
}
fn t84() {
    let mut v: Vec<PathBuf> = vec!["b".into(), "a".into()];
    v.sort();
    println!("{:?}", v.iter().map(|p| p.display().to_string()).collect::<Vec<_>>());
}
fn t85() {
    let v: Vec<Duration> = vec![1, 2].into_iter().map(Duration::from_secs).collect();
    println!("{:?} {:?}", v.iter().sum::<Duration>(), v.iter().max());
}
fn t86() {
    let v = vec![Duration::from_millis(5)];
    println!("{:?}", v.iter().map(|d| d.as_millis()).collect::<Vec<_>>());
}
fn t87() {
    let v: Vec<String> = "a,b".split(',').map(String::from).collect();
    println!("{:?}", v);
}
fn t88() {
    let v: Vec<String> = "a,b".split(',').map(str::to_string).collect();
    println!("{:?}", v);
}
fn t89() {
    let v: Vec<String> = "a,b".split(',').map(ToString::to_string).collect();
    println!("{:?}", v);
}
fn t90() {
    let v: Vec<&str> = " a , b ".split(',').map(str::trim).collect();
    println!("{:?}", v);
}
fn t91() {
    let v: Vec<i32> = "1 2 x".split(' ').filter_map(|s| s.parse().ok()).collect();
    println!("{:?}", v);
}
fn t92() {
    let v: Vec<i32> = "1 2 x".split(' ').flat_map(|s| s.parse::<i32>()).collect();
    println!("{:?}", v);
}
fn t93() {
    let v: Result<Vec<i32>, _> = "1 2 x".split(' ').map(|s| s.parse::<i32>()).collect();
    println!("{:?}", v.is_err());
}
fn t94() {
    let v: Option<Vec<u32>> = "123".chars().map(|c| c.to_digit(10)).collect();
    println!("{:?}", v);
}
fn t95() {
    let v: HashSet<char> = "hello".chars().collect();
    println!("{}", v.len());
}
fn t96() {
    let v: BTreeSet<String> = "b a b".split(' ').map(String::from).collect();
    println!("{:?}", v);
}
fn t97() {
    let v: String = "hello".chars().rev().collect();
    println!("{}", v);
}
fn t98() {
    let v: String = vec!["a", "b"].into_iter().collect();
    println!("{}", v);
}
fn t99() {
    let v: String = bm().keys().cloned().collect();
    println!("{}", v);
}
fn t100() {
    let v: String = bm().keys().map(|s| s.as_str()).collect::<Vec<_>>().concat();
    println!("{}", v);
}
fn t101() {
    let v = "a=1\nb=2";
    let m: BTreeMap<String, i32> = v.lines().filter_map(|l| l.split_once('=')).map(|(k, v)| (k.to_string(), v.parse().unwrap())).collect();
    println!("{:?}", m);
}
fn t102() {
    let mut v = vec![("b", 2), ("a", 2), ("c", 1)];
    v.sort_by_key(|(n, c)| (*c, *n));
    println!("{:?}", v);
}
fn t103() {
    let mut v = vec![("b", 2), ("a", 2), ("c", 1)];
    v.sort_by_key(|&(n, c)| (std::cmp::Reverse(c), n));
    println!("{:?}", v);
}
fn t104() {
    let mut v = vec!["bb".to_string(), "a".to_string()];
    v.sort_by_key(|s| s.len());
    println!("{:?}", v);
}
fn t105() {
    let mut v = vec![2.5, 1.5];
    v.sort_by(|a, b| a.partial_cmp(b).unwrap());
    println!("{:?}", v);
}
fn t106() {
    let v = vec![1, 2, 3];
    println!("{:?} {:?}", v.get(1).map(|x| x * 2), v.first().map(|x| *x));
}
fn t107() {
    let v = vec!["a".to_string()];
    println!("{:?} {:?}", v.get(0).map(String::as_str), v.get(5).cloned());
}
fn t108() {
    let v = vec!["a".to_string()];
    let r: Option<&String> = v.first();
    println!("{:?}", r);
}
fn t109() {
    let o: Option<i32> = Some(3);
    println!("{:?} {:?}", o.map(|x| x + 1).filter(|x| *x > 3), o.and_then(|x| x.checked_sub(5)).or_else(|| Some(0)));
}
fn t110() {
    let o: Option<String> = None;
    println!("{}", o.as_deref().unwrap_or("none"));
}
fn t111() {
    let o = Some("a".to_string());
    println!("{:?} {:?}", o.as_ref().map(|s| s.len()), o.iter().count());
}
fn t112() {
    let r: Result<i32, String> = "4".parse::<i32>().map_err(|e| e.to_string());
    println!("{:?}", r.and_then(|x| if x > 3 { Ok(x) } else { Err("low".to_string()) }));
}
fn t113() {
    let r: Result<i32, std::num::ParseIntError> = "x".parse::<i32>();
    println!("{}", r.map(|x| x.to_string()).unwrap_or_else(|e| e.to_string()));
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
    println!("-- 53");
    t53();
    println!("-- 54");
    t54();
    println!("-- 55");
    t55();
    println!("-- 56");
    t56();
    println!("-- 57");
    t57();
    println!("-- 58");
    t58();
    println!("-- 59");
    t59();
    println!("-- 60");
    t60();
    println!("-- 61");
    t61();
    println!("-- 62");
    t62();
    println!("-- 63");
    t63();
    println!("-- 64");
    t64();
    println!("-- 65");
    t65();
    println!("-- 66");
    t66();
    println!("-- 67");
    t67();
    println!("-- 68");
    t68();
    println!("-- 69");
    t69();
    println!("-- 70");
    t70();
    println!("-- 71");
    t71();
    println!("-- 72");
    t72();
    println!("-- 73");
    t73();
    println!("-- 74");
    t74();
    println!("-- 75");
    t75();
    println!("-- 76");
    t76();
    println!("-- 77");
    t77();
    println!("-- 78");
    t78();
    println!("-- 79");
    t79();
    println!("-- 80");
    t80();
    println!("-- 81");
    t81();
    println!("-- 82");
    t82();
    println!("-- 83");
    t83();
    println!("-- 84");
    t84();
    println!("-- 85");
    t85();
    println!("-- 86");
    t86();
    println!("-- 87");
    t87();
    println!("-- 88");
    t88();
    println!("-- 89");
    t89();
    println!("-- 90");
    t90();
    println!("-- 91");
    t91();
    println!("-- 92");
    t92();
    println!("-- 93");
    t93();
    println!("-- 94");
    t94();
    println!("-- 95");
    t95();
    println!("-- 96");
    t96();
    println!("-- 97");
    t97();
    println!("-- 98");
    t98();
    println!("-- 99");
    t99();
    println!("-- 100");
    t100();
    println!("-- 101");
    t101();
    println!("-- 102");
    t102();
    println!("-- 103");
    t103();
    println!("-- 104");
    t104();
    println!("-- 105");
    t105();
    println!("-- 106");
    t106();
    println!("-- 107");
    t107();
    println!("-- 108");
    t108();
    println!("-- 109");
    t109();
    println!("-- 110");
    t110();
    println!("-- 111");
    t111();
    println!("-- 112");
    t112();
    println!("-- 113");
    t113();
}
