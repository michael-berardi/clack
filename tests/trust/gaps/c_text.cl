use std::ffi::{c_char, CStr, CString};
extern "C" { #[axiom] fn gai_strerror(code: i32) -> *const c_char; }
fn why(code: i32) -> Option<String> {
    let p = unsafe { gai_strerror(code) }; if p.is_null() { return None; }
    let Ok(name) = unsafe { CStr::from_ptr(p) }.to_str() else { return None; };
    let Ok(again) = CString::new(name) else { return None; };
    println!("{}", again.as_bytes().len() == name.len()); Some(name.to_string())
}
fn bytes(code: i32) -> Vec<u8> { unsafe { CStr::from_ptr(gai_strerror(code)) }.to_bytes().to_vec() }
fn main() {
    let text = why(8); println!("{:?}", text.as_ref().map(|t| t.len() > 3 && !t.contains('\0')));
    println!("{}", String::from_utf8(bytes(8)).unwrap() == text.unwrap());
    let kept = unsafe { CStr::from_ptr(gai_strerror(8)) }.to_owned(); println!("{}", kept.to_bytes() == bytes(8).as_slice());
}
