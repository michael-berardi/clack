// Raw pointers as ported Rust writes them: addresses, which only C follows.
use std::ffi::c_void;
use std::ptr;
#[repr(C)] struct Pair { a: i32, b: i32 }
type Handle = *mut c_void;
struct Holder { at: *const u8, h: Handle }
extern "C" {
    #[axiom] #[link_name("strlen")] fn len(s: *const std::os::raw::c_char) -> usize;
    #[axiom] #[link_name("memset")] fn set(to: *mut c_void, byte: i32, n: usize) -> *mut c_void;
    #[axiom] #[link_name("memcpy")] fn copy(to: *mut u8, from: *const u8, n: usize) -> *mut u8;
    #[axiom] #[link_name("getenv")] fn env(name: *const u8) -> *const u8;
}
fn fill(v: &mut Vec<u8>) { unsafe { set(v.as_mut_ptr() as *mut c_void, 9, v.len()); } }
fn main() {
    let mut p = Pair { a: 1, b: 2 };
    let mut n: i32 = 5;
    let mut v = vec![1u8, 2, 3];
    let w = vec![7u8, 8, 9];
    let none: *mut u8 = ptr::null_mut();
    let h = Holder { at: std::ptr::null(), h: ptr::null_mut() };
    let kept = vec![h.at, unsafe { env("HOME".as_ptr()) }];
    for p in kept.iter() { println!("null {}", p.is_null()); }
    println!("{}", none as usize);
    unsafe {
        println!("{}", len("hello".as_ptr()));
        println!("{}", len(c"hey".as_ptr()));
        set(&mut p as *mut Pair as *mut c_void, 1, 4);
        set(&mut n as *mut i32 as *mut c_void, 0, 4);
        copy(v.as_mut_ptr(), w.as_ptr(), 2);
        let e = env("NO_SUCH_VARIABLE_HERE".as_ptr());
        println!("{} {} {}", e.is_null(), none.is_null(), h.at.is_null() && h.h.is_null());
        println!("{}", len(env("HOME".as_ptr())) > 0);
        let a = set(&mut n, 0, 1); println!("{}", a.is_null());
    }
    println!("{} {} {} {:?}", p.a, p.b, n, v);
    fill(&mut v);
    println!("{:?}", v);
}
