use std::collections::hash_map::DefaultHasher; use std::hash::{Hash, Hasher}; use std::collections::{BTreeMap, BTreeSet, VecDeque}; use std::path::{Path, PathBuf}; use std::time::Duration; use std::net::{IpAddr, Ipv4Addr, SocketAddr}; use std::sync::Arc;
#[derive(Hash)] struct P { a: u32, b: String, c: Option<Vec<u8>>, d: (i8, bool, char) }
#[derive(Hash)] struct T(u16, i64); #[derive(Hash)] struct Z;
#[derive(Hash)] enum E { A, B(u8), C { x: i64 } }
#[derive(Hash, Clone, Copy)] #[repr(u8)] enum R { X = 3, Y, Q = 200 }
#[derive(Hash)] enum N { X = -3, Y } #[derive(Hash)] enum Only { This(u32) }
fn main() {
    macro_rules! h { ($e:expr) => {{ let mut h = DefaultHasher::new(); $e.hash(&mut h); println!("{:016x} {}", h.finish(), stringify!($e)); }} }
    h!(1u8); h!(1i8); h!(-1i16); h!(1u32); h!(-5i64); h!(7usize); h!(true); h!('x'); h!("text of nine"); h!("text".to_string());
    h!(vec![1u8, 2, 3]); h!([1u32, 2, 3]); h!(vec!["a", "b"]); h!(Some(3u32)); h!(None::<u32>); h!((1u8, "a", 3u64)); h!(b"abcdefghijklmnop");
    h!(P { a: 1, b: "q".into(), c: Some(vec![9]), d: (-1, true, 'z') }); h!(T(1, 2)); h!(Z); h!(E::A); h!(E::B(3)); h!(E::C { x: 1 });
    h!(R::X); h!(R::Y); h!(R::Q); h!(N::X); h!(N::Y); h!(Only::This(4));
    h!(Path::new("/a//b/./c")); h!(PathBuf::from("a/b/")); h!(Path::new("./a")); h!(Path::new("/")); h!(Path::new("a/.")); h!(std::ffi::OsString::from("os"));
    h!(Duration::from_millis(1500)); h!(Ipv4Addr::new(127, 0, 0, 1)); h!("10.0.0.1".parse::<IpAddr>().unwrap()); h!("[::1]:80".parse::<SocketAddr>().unwrap());
    h!(BTreeMap::from([(1u8, "a"), (2, "b")])); h!(BTreeSet::from([3i32, 1])); h!(VecDeque::from([3i32, 1])); h!(Arc::new(5u32)); h!(Box::new("b".to_string())); h!(&Box::new(4u16));
    h!(Ok::<u8, String>(1)); h!(Err::<u8, String>("e".into())); h!(1u8.cmp(&2)); h!(std::io::ErrorKind::NotFound == std::io::ErrorKind::NotFound); h!(&["x", "y"][..]);
    let mut h = DefaultHasher::new(); h.write(b"abc"); h.write_u16(1); h.write_u64(77); h.write(b"0123456789abcdef"); h.write_u8(1); println!("{:x} {:x}", h.finish(), h.clone().finish());
    let a: Vec<u64> = (0..20).map(|n| { let mut h = DefaultHasher::new(); "x".repeat(n).hash(&mut h); h.finish() }).collect(); println!("{:x?}", a);
}
