use std::collections::*;
use std::ffi::*;
use std::path::*;
use std::rc::Rc;
use std::sync::*;
use std::time::Duration;
fn t0() {
    println!("{:?}", Path::new("a/b/c.txt").ancestors().map(|p| p.to_path_buf()).collect::<Vec<PathBuf>>());
}
fn t1() {
    for p in Path::new("a/b/c.txt").ancestors() {
        print!("{:?} ", p);
    }
}
fn t2() {
    println!("{:?}", Path::new("a/b/c.txt").ancestors().map(|p| p.display().to_string()).collect::<Vec<_>>());
}
fn t3() {
    println!("{:?}", Path::new("a/b/c.txt").ancestors().nth(1).unwrap());
}
fn t4() {
    println!("{:?}", Path::new("a/b/c.txt").ancestors().find(|p| p.ends_with("b")));
}
fn t5() {
    println!("{:?}", "aB".chars().flat_map(|c| c.to_uppercase()).collect::<String>());
}
fn t6() {
    println!("{:?}", "aB".chars().flat_map(char::to_lowercase).collect::<String>());
}
fn t7() {
    println!("{:?}", "aB".chars().map(|c| c.to_uppercase().next().unwrap()).collect::<String>());
}
fn t8() {
    println!("{:?}", "aB".chars().map(|c| c.to_uppercase().to_string()).collect::<String>());
}
fn t9() {
    let p = Path::new("a/b");
    println!("{:?}", p.iter().filter_map(|c| c.to_str()).collect::<Vec<_>>());
}
fn t10() {
    let p = Path::new("a/b");
    println!("{:?}", p.iter().map(|c| c.to_string_lossy().to_string()).collect::<Vec<_>>());
}
fn t11() {
    let p = Path::new("a/b");
    println!("{:?}", p.components().filter_map(|c| c.as_os_str().to_str()).collect::<Vec<_>>());
}
fn t12() {
    let p = Path::new("a/b");
    println!(
        "{:?}",
        p.components()
            .filter_map(|c| match c {
                Component::Normal(s) => s.to_str(),
                _ => None,
            })
            .collect::<Vec<_>>()
    );
}
fn t13() {
    let p = Path::new("a/b");
    println!("{:?}", p.components().filter(|c| matches!(c, Component::Normal(_))).count());
}
fn t14() {
    let r: Rc<str> = Rc::from("a");
    println!("{}", r);
}
fn t15() {
    let v: Vec<Rc<str>> = vec![Rc::from("a"), "b".into()];
    println!("{:?}", v);
}
fn t17() {
    let v = ["a", "b"].iter().map(|s| Rc::new(s.to_string())).collect::<Vec<_>>();
    println!("{:?}", v);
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
    println!("-- 17");
    t17();
}
