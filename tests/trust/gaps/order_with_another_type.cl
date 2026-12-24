use std::sync::{Arc, Mutex};
#[derive(Clone, Copy, PartialEq, Eq)] struct Utc; #[derive(Clone, Copy, PartialEq, Eq)] struct Fixed { o: i32 }
trait Zone: Copy {} impl Zone for Utc {} impl Zone for Fixed {}
#[derive(Clone, Copy)] struct D<Tz> { s: i64, tz: Tz }
impl<A: Zone, B: Zone> PartialEq<D<B>> for D<A> { fn eq(&self, o: &D<B>) -> bool { self.s == o.s } }
impl<A: Zone> Eq for D<A> {}
impl<A: Zone, B: Zone> PartialOrd<D<B>> for D<A> { fn partial_cmp(&self, o: &D<B>) -> Option<std::cmp::Ordering> { self.s.partial_cmp(&o.s) } }
impl<A: Zone> Ord for D<A> { fn cmp(&self, o: &D<A>) -> std::cmp::Ordering { self.s.cmp(&o.s) } }
trait ToSql { fn to_sql(&self) -> String; }
impl ToSql for str { fn to_sql(&self) -> String { self.to_string() } }
impl ToSql for i64 { fn to_sql(&self) -> String { self.to_string() } }
impl<T: ToSql> ToSql for Option<T> { fn to_sql(&self) -> String { match self { Some(x) => x.to_sql(), None => "null".into() } } }
impl<T: ToSql + ?Sized> ToSql for &T { fn to_sql(&self) -> String { (**self).to_sql() } }
impl<T: ToSql + ?Sized> ToSql for Arc<T> { fn to_sql(&self) -> String { (**self).to_sql() } }
fn main() {
  let a = D { s: 1, tz: Utc }; let b = D { s: 2, tz: Fixed { o: 3 } };
  println!("{} {} {} {} {}", b > a, a > b, a == b, a <= a, b.max(b).s);
  let r: Result<D<Fixed>, String> = Ok(b); println!("{}", r.is_ok_and(|until| until > a));
  let mut v = vec![b, D { s: 0, tz: Fixed { o: 1 } }]; v.sort(); println!("{}", v[0].s);
  let t: Arc<str> = Arc::from("text"); let o = Some(&t); println!("{} {}", ToSql::to_sql(&o), t.to_sql());
  println!("{}", ToSql::to_sql(&Some(Arc::new(5i64))));
}
