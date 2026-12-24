use std::path::*;
fn t0() {
    let v: Vec<PathBuf> = Path::new("a/b").ancestors().map(|p| p.to_path_buf()).collect();
    println!("{:?}", v);
}
fn t1() {
    let v: Vec<PathBuf> = ["a", "b"].iter().map(|p| Path::new(p).to_path_buf()).collect();
    println!("{:?}", v);
}
fn t2() {
    let v: Vec<PathBuf> = ["a", "b"].iter().map(|p| PathBuf::from(p)).collect();
    println!("{:?}", v);
}
fn t3() {
    let v: Vec<PathBuf> = ["a", "b"].iter().map(|p| Path::new("x").join(p)).collect();
    println!("{:?}", v);
}
fn t4() {
    let q = vec![PathBuf::from("a")];
    let v: Vec<PathBuf> = q.iter().map(|p| p.to_path_buf()).collect();
    println!("{:?}", v);
}
fn t5() {
    let q = vec![PathBuf::from("a")];
    let v: Vec<PathBuf> = q.iter().cloned().collect();
    println!("{:?}", v);
}
fn t6() {
    let q = vec![PathBuf::from("a")];
    let v: Vec<&Path> = q.iter().map(|p| p.as_path()).collect();
    println!("{:?}", v);
}
fn t7() {
    let q = vec![PathBuf::from("a/b")];
    let v: Vec<&Path> = q.iter().filter_map(|p| p.parent()).collect();
    println!("{:?}", v);
}
fn t8() {
    let q = vec![PathBuf::from("a/b.x")];
    let v: Vec<&str> = q.iter().filter_map(|p| p.file_name()?.to_str()).collect();
    println!("{:?}", v);
}
fn t9() {
    let q = vec![PathBuf::from("a/b.x")];
    let v: Vec<String> = q.iter().filter_map(|p| Some(p.file_name()?.to_str()?.to_string())).collect();
    println!("{:?}", v);
}
fn t10() {
    let mut t = String::new();
    t.extend("ab".chars().flat_map(|c| c.to_uppercase()));
    println!("{:?}", t);
}
fn t11() {
    let mut t = String::new();
    for c in "ab".chars() {
        t.extend(c.to_uppercase());
    }
    println!("{:?}", t);
}
fn t12() {
    let mut t = String::new();
    for c in "ab".chars() {
        for u in c.to_uppercase() {
            t.push(u);
        }
    }
    println!("{:?}", t);
}
fn t13() {
    let w = "hello";
    let mut c = w.chars();
    let t = match c.next() {
        Some(f) => f.to_uppercase().collect::<String>() + c.as_str(),
        None => String::new(),
    };
    println!("{:?}", t);
}
fn t14() {
    let w = "hello";
    let mut c = w.chars();
    let t: String = match c.next() {
        Some(f) => f.to_uppercase().chain(c).collect(),
        None => String::new(),
    };
    println!("{:?}", t);
}
fn t15() {
    let a: Vec<String> = "ab cd"
        .split(' ')
        .map(|w| {
            let mut c = w.chars();
            c.next().map(|f| f.to_uppercase().to_string() + c.as_str()).unwrap_or_default()
        })
        .collect();
    println!("{:?}", a);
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
}
