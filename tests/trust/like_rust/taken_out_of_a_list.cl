use std::mem;
struct N { v: i64, next: Option<Box<N>> }
fn cut(n: &mut N) -> Option<Box<N>> { n.next.take() }
fn main() {
    let mut l = vec![Some("a".to_string()), None];
    let x = l[0].take(); println!("{:?} {:?}", x, l);
    let mut n = N { v: 1, next: Some(Box::new(N { v: 2, next: None })) };
    let c = cut(&mut n); println!("{} {}", c.unwrap().v, n.next.is_none());
    let mut o = Some(3); let r = o.replace(o.unwrap() + 1); println!("{:?} {:?}", r, o);
    let g = o.get_or_insert(9); *g += 1; println!("{:?}", o);
    let mut s = "abc".to_string(); let t = mem::replace(&mut s, String::new()); println!("[{}] [{}]", s, t);
}
