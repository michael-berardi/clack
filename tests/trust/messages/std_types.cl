use std::fmt;
#[derive(Debug,Clone,PartialEq)] enum E { Bad(String), Worse{ code:i32 } }
#[derive(Debug,PartialEq)] struct P{x:i32,y:f64}
struct NoDbg;
fn t<F:FnOnce()>(f:F){ let r=std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)); match r { Ok(_)=>println!("ok"), Err(p)=>println!("<{}>",said(p)) } }
fn g<T:fmt::Debug+PartialEq>(a:T,b:T){ assert_eq!(a,b); }
fn main(){
 t(||{ let r:Result<i32,String>=Err("a\"b".to_string()); r.unwrap(); });
 t(||{ let r:Result<i32,E>=Err(E::Worse{code:3}); r.expect("no config"); });
 t(||{ let r:Result<i32,E>=Err(E::Bad("q".into())); r.unwrap(); });
 t(||{ let r:Result<i32,E>=Ok(4); r.unwrap_err(); });
 t(||{ let r:Result<i32,E>=Ok(4); r.expect_err("should fail"); });
 t(||{ let r:Option<i32>=None; r.unwrap(); });
 t(||{ let r:Option<NoDbg>=None; r.expect("a thing"); });
 t(||{ let n=3; let m=format!("dyn {}",n); let r:Option<i32>=None; r.expect(&m); });
 t(||{ assert_eq!(1+1,3); });
 t(||{ assert_eq!(1+1,3,"sum of {}",7); });
 t(||{ assert_ne!("a","a"); });
 t(||{ assert_ne!("a","a","same"); });
 t(||{ assert_eq!(P{x:1,y:2.0},P{x:1,y:3.5}); });
 t(||{ assert_eq!(vec![Some(1)],vec![None]); });
 t(||{ let a=1; let b = 2; assert!(a  ==   b); });
 t(||{ let v=vec![1,2]; assert!(v.iter().any(|x| *x>3) && !v.is_empty()); });
 t(||{ let v=vec![1,2]; assert!(v.len()==3,"len {}",v.len()); });
 t(||{ let v=vec![1,2]; assert!(v.len()==3,"plain"); });
 t(||{ let a:Option<&str>=None; assert!(matches!(a, Some("x") | Some("y"))); });
 t(||{ g("x".to_string(),"y".to_string()); });
 t(||{ let r:Result<i32,std::num::ParseIntError>="z".parse::<i32>(); r.unwrap(); });
 t(||{ let r:Result<i32,Box<dyn std::error::Error>>=Err("boxed".into()); r.unwrap(); });
 t(||{ std::fs::read_to_string("/nope/x").unwrap(); });
 t(||{ unreachable!(); });
 t(||{ unreachable!("x {}",1); });
 t(||{ todo!(); });
 t(||{ unimplemented!("later"); });
 t(||{ panic!(); });
 t(||{ let a:&[u8]=b"ab"; assert_eq!(a, b"ac"); });
 t(||{ let r:Result<(),()>=Err(()); r.unwrap(); });
}
