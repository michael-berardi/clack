use std::{ptr, sync::Arc};
struct N { v: i64 }
fn same(a: &N, b: &N) -> bool { ptr::eq(a, b) }
fn main() {
    let l = vec![N { v: 1 }, N { v: 1 }]; let r = &l[1]; println!("{} {} {}", same(&l[0], &l[1]), same(r, &l[1]), l[0].v);
    let k = vec![vec![1], vec![1]]; let mut r = &k[0]; for x in &k { r = x; } println!("{} {}", ptr::eq(r, &k[1]), std::ptr::eq(r, &k[0]));
    let (a, b) = (5i64, 5i64); println!("{} {}", ptr::eq(&a, &a), ptr::eq(&a, &b));
    let a = Arc::new(N { v: 1 }); let b = a.clone(); println!("{}", ptr::eq(&*a, &*b));
    let (s, t) = ("ab".to_string(), "ab".to_string()); println!("{} {}", ptr::eq(&s, &t), ptr::eq(&s, &s));
}
