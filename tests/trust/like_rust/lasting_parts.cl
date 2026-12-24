struct Theme { name: &'static str, colors: [u32; 3], nested: Inner }
struct Inner { list: [&'static str; 2] }
const DARK: Theme = Theme { name: "dark", colors: [1, 2, 3], nested: Inner { list: ["a", "b"] } };
static LIGHT: Theme = Theme { name: "light", colors: [4, 5, 6], nested: Inner { list: ["c", "d"] } };
fn theme(d: bool) -> &'static Theme { if d { &DARK } else { &LIGHT } }
fn colors(d: bool) -> &'static [u32] { match d { true => &DARK.colors, false => &LIGHT.colors } }
fn first(d: bool) -> &'static str { theme(d).nested.list[0] }
fn color(i: usize) -> &'static u32 { &DARK.colors[i] }
fn find(n: u32) -> Option<&'static u32> { DARK.colors.iter().find(|c| **c == n) }
fn main() { println!("{} {:?} {:?} {} {} {:?} {:?}", theme(true).name, colors(true), colors(false), first(true), color(2), find(2), find(9));
  let own = DARK.colors; let mut other = DARK; other.colors[0] = 100; println!("{:?} {:?} {:?}", own, other.colors, DARK.colors); }
