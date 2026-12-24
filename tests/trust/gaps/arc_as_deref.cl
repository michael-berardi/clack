use std::rc::Rc;
use std::sync::Arc;
struct Row { model: Option<Arc<str>>, n: Option<Rc<i32>>, l: Option<Arc<Vec<String>>> }
trait Sql { fn sql(&self) -> String; }
impl Sql for str { fn sql(&self) -> String { format!("'{}'", self) } }
impl Sql for i32 { fn sql(&self) -> String { format!("{}", self) } }
impl<T: Sql + ?Sized> Sql for &T { fn sql(&self) -> String { (**self).sql() } }
impl<T: Sql> Sql for Option<T> { fn sql(&self) -> String { match self { Some(x) => x.sql(), None => "null".to_string() } } }
fn len(t: Option<&str>) -> usize { t.map_or(0, |t| t.len()) }
fn main() {
    let r = Row { model: Some(Arc::from("gpt")), n: Some(Rc::new(4)), l: Some(Arc::new(vec!["a".to_string()])) };
    println!("{} {} {}", Sql::sql(&r.model.as_deref()), Sql::sql(&r.n.as_deref()), len(r.model.as_deref()));
    println!("{:?} {:?}", r.model.as_deref(), r.l.as_deref().map(|l| l.len()));
    if r.model.as_deref() == Some("gpt") { println!("yes"); } let none: Option<Arc<str>> = None; println!("{}", none.as_deref().unwrap_or("-"));
    let kept = r.model.as_deref().map(|m| m.to_uppercase()); println!("{:?}", kept);
}
