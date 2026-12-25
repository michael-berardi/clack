use std::collections::{HashMap,BTreeMap}; use std::sync::{Arc,Mutex}; use std::rc::Rc; use std::path::PathBuf;
#[derive(Debug,Clone,PartialEq)] struct Deep{ name:String, at:Option<Box<Deep>>, m:BTreeMap<String,Vec<i32>> }
#[derive(Clone)] struct Own(i32);
impl std::fmt::Debug for Own { fn fmt(&self,f:&mut std::fmt::Formatter)->std::fmt::Result { write!(f,"Own#{}",self.0) } }
impl PartialEq for Own { fn eq(&self,o:&Own)->bool{ self.0%10==o.0%10 } }
#[derive(Debug,PartialEq,Eq,Clone,Copy,PartialOrd,Ord)] enum K{A,B}
fn t<F:FnOnce()>(f:F){ let r=std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)); match r { Ok(_)=>println!("ok"), Err(p)=>println!("<{}>",said(p)) } }
macro_rules! same { ($a:expr,$b:expr) => { assert_eq!($a,$b) }; }
macro_rules! holds { ($a:expr) => { assert!($a) }; }
fn boom()->Result<Vec<u8>,std::io::Error>{ Err(std::io::Error::new(std::io::ErrorKind::Other,"mine")) }
fn show<T:std::fmt::Debug,E:std::fmt::Debug>(r:Result<T,E>)->T{ r.unwrap() }
fn main(){
 t(||{ assert_eq!(Own(3),Own(4)); }); t(||{ assert_eq!(Own(3),Own(13)); });
 t(||{ assert_ne!(Own(3),Own(13),"own {}",1); });
 t(||{ assert_eq!(vec![Own(1)],vec![Own(2)]); });
 t(||{ let d=Deep{name:"a".into(),at:None,m:BTreeMap::new()}; let mut e=d.clone(); e.at=Some(Box::new(d.clone())); e.m.insert("k".into(),vec![1]); assert_eq!(d,e); });
 t(||{ assert_eq!(PathBuf::from("/a/b"),PathBuf::from("/a/c")); });
 t(||{ assert_eq!(Some(PathBuf::from("/a/b")),None); });
 t(||{ let a=Arc::new(5); assert_eq!(*a,6); assert!(false); }); t(||{ let a=Rc::new(5); assert_eq!(a,Rc::new(6)); });
 t(||{ let mut m:HashMap<String,i32>=HashMap::new(); m.insert("z".into(),2); assert_eq!(m.get("z"),Some(&3)); });
 t(||{ assert_eq!((1,"a",2.5),(1,"a",2.0)); }); t(||{ assert_eq!(K::A,K::B); }); t(||{ assert_eq!('a','\n'); }); t(||{ assert_eq!(1u8 as f32/3.0,0.5f32); });
 t(||{ same!(1+2,4); }); t(||{ holds!(1+2==4); }); t(||{ holds!(Some(3).is_none()); });
 t(||{ boom().unwrap(); }); t(||{ boom().expect("read it"); }); t(||{ show::<i32,String>(Err("e".into())); }); t(||{ show::<i32,K>(Err(K::B)); });
 t(||{ let r:Result<i32,&str>=Err("s"); r.expect(&format!("n {}",4)); });
 t(||{ let s=String::from("abcdef"); let r:Option<i32>=None; r.expect(&s[..3]); });
 t(||{ let r:Result<i32,(i32,String)>=Err((1,"x".into())); r.unwrap(); });
 t(||{ let r:Result<i32,Arc<K>>=Err(Arc::new(K::A)); r.unwrap(); });
 t(||{ let m=Arc::new(Mutex::new(1)); let n=m.clone(); let _=std::thread::spawn(move||{ let _g=n.lock().unwrap(); panic!("x"); }).join(); let _x=m.lock().unwrap(); });
 t(||{ let s="long ".repeat(300); let e:Result<i32,String>=Err(s); e.unwrap(); });
 t(||{ let a=[1,2,3]; let b=vec![1,2,4]; assert_eq!(a,b[..]); }); t(||{ let a=[1,2,3]; assert_eq!(&a[1..],&[9]); });
 t(||{ assert!(  !vec![1].is_empty()   &&
       (3 -1)*2 >  7
       || "a b".len()==-1i32 as usize ); });
 t(||{ let v:Vec<i64>=vec![]; assert!(v.iter().map(|x|x*2).collect::<Vec<i64>>().len()>=1); });
 t(||{ let v:Vec<i64>=vec![]; assert!(v
      .iter()
      .any(|&x| x==1)); });
 t(||{ let n=5; assert!((1..3).contains(&n)); }); t(||{ let n=-5i32; assert!(n>-1&&n!=- 3); });
 t(||{ let r=&5; assert!(*r==4); }); t(||{ let o:Option<i32>=Some(1); assert!(matches!(o,None)); }); t(||{ let x=5; assert!(if x>6 {true} else {false}); });
 t(||{ assert!(u8::try_from(300i32).is_ok(),); }); t(||{ let a=[1,2]; assert!(a [0]==2,"m {}",a[1]); });
 t(||{ let r="7x".parse::<f64>(); r.unwrap(); }); t(||{ "x".parse::<bool>().unwrap(); }); t(||{ String::from_utf8(vec![255]).unwrap(); });
 t(||{ let r:Result<u8,_>=u8::try_from(300i32); r.unwrap(); }); t(||{ let r:Result<Option<i32>,i32>=Ok(None); r.unwrap_err(); });
 t(||{ assert_eq!((),()); }); t(||{ let a:Result<i32,String>=Ok(1); assert_eq!(a,Err("x".to_string())); });
 t(||{ let x:u64=u64::MAX; assert_eq!(x,0,"{x} {}",2); });
 t(||{ let s=Some("a".to_string()); assert_eq!(s.as_deref(),Some("b")); }); t(||{ let s=String::from("a"); assert_eq!(s,"b"); });
 t(||{ assert_eq!(1.cmp(&2),std::cmp::Ordering::Greater); });
}
