// `vec![&o]` of a `&String` holds places, also where a chain goes over it at once.
fn same<X>(x: X) -> X { x }
fn f1<'a>(o: &'a String) -> &'a String { vec![&o].into_iter().next().unwrap() }
fn f2<'a>(o: &'a String) -> &'a String { let v = vec![&o]; let r = v.into_iter().next().unwrap(); r }
fn f3<'a>(o: &'a String) -> &'a String { let v = vec![&o]; v[0] }
fn f4<'a>(o: &'a String) -> &'a String { Some(&o).unwrap() }
fn f5<'a>(o: &'a String) -> &'a String { let v = [&o]; for x in v { return x; } o }
fn f6<'a>(o: &'a String) -> &'a str { vec![&o].into_iter().next().unwrap() }
fn f7<'a>(o: &'a String) -> &'a String { vec![&o].pop().unwrap() }
fn f8<'a>(o: &'a String) -> &'a String { vec![o].into_iter().next().unwrap() }
fn f9<'a>(o: &'a String) -> &'a String { vec![&o].into_iter().find(|x| x.len() > 2).unwrap() }
fn f10<'a>(o: &'a String) -> &'a String { vec![&o].into_iter().last().unwrap() }
fn f11<'a>(o: &'a String) -> &'a String { vec![&o].into_iter().max_by_key(|x| x.len()).unwrap() }
fn f12<'a>(o: &'a String) -> usize { let k = vec![&o].into_iter().next().unwrap(); k.len() }
fn f13<'a>(o: &'a String) -> usize { let v = vec![&o, &o]; let k = v.into_iter().next().unwrap(); let j = format!("{}zz", k); j.len() + k.len() }
fn main() {
    let o = format!("{} text long enough for the heap", 1);
    println!("{}", same(f1(&o)));
    println!("{}", same(f2(&o)));
    println!("{}", same(f3(&o)));
    println!("{}", same(f4(&o)));
    println!("{}", same(f5(&o)));
    println!("{}", same(f6(&o)));
    println!("{}", same(f7(&o)));
    println!("{}", same(f8(&o)));
    println!("{}", same(f9(&o)));
    println!("{}", same(f10(&o)));
    println!("{}", same(f11(&o)));
    println!("{}", same(f12(&o)));
    println!("{}", same(f13(&o)));
}
