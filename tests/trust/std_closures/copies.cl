use std::collections::*;
fn f<T: Clone>(x: &T) -> T {
    x.clone()
}
fn f2<T: Copy>(x: &T) -> T {
    *x
}
fn f3<'a>(x: &&'a str) -> &'a str {
    *x
}
fn f5<'a>(x: &&'a i32) -> &'a i32 {
    *x
}
fn t0() {
    let mut all: Vec<&str> = Vec::new();
    {
        let l = vec!["a", "b"];
        all.push(f(&l[0]));
    }
    println!("{:?}", all);
}
fn t1() {
    let mut all: Vec<&str> = Vec::new();
    {
        let l = vec!["a", "b"];
        all.push(f2(&l[0]));
    }
    println!("{:?}", all);
}
fn t2() {
    let mut all: Vec<&str> = Vec::new();
    {
        let l = vec!["a", "b"];
        all.push(f3(&l[0]));
    }
    println!("{:?}", all);
}
fn t3() {
    let n = 5;
    let mut all: Vec<&i32> = Vec::new();
    {
        let l = vec![&n];
        all.push(f5(&l[0]));
    }
    println!("{:?}", all);
}
fn t4() {
    let n = 5;
    let mut all: Vec<&i32> = Vec::new();
    {
        let l = vec![&n];
        all.push(f(&l[0]));
    }
    println!("{:?}", all);
}
fn t6() {
    let n = "x";
    let mut all: Vec<&str> = Vec::new();
    {
        let l = n;
        let p = &l;
        all.push(f(p));
    }
    println!("{:?}", all);
}
fn t7() {
    let v = vec!["a", "b"];
    for x in v.iter() {
        let y: &str = x;
        print!("{y}");
    }
}
fn t8() {
    let v = vec!["a".to_string()];
    let r: Vec<&String> = v.iter().collect();
    for x in &r {
        let y: &str = x;
        let z: &String = x;
        print!("{y}{z}");
    }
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
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
    println!("-- 8");
    t8();
}
