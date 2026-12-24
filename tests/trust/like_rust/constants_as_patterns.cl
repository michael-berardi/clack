const LOW: u8 = b'a'; const HIGH: u8 = b'z'; const FLAG: u32 = 1 << 3; const NAME: &str = "nm"; const RAW: &[u8] = b"raw"; const PAIR: (i32, bool) = (4, true);
const ON: bool = true; const NEG: i64 = -5; const LIST: [i32; 2] = [1, 2]; const ALIAS: u32 = FLAG; const HALF: f64 = 0.5;
#[derive(Debug, Clone, Copy, PartialEq, Eq)] enum Color { Red, Green, Rgb(u8, u8, u8) }
const BEST: Color = Color::Green; const DARK: Color = Color::Rgb(0, 0, 0);
#[derive(PartialEq, Eq, Clone, Copy)] struct Code { n: u16 }
impl Code { const NOT_FOUND: Code = Code { n: 404 }; const OK: Code = Code::made(200); const fn made(n: u16) -> Code { Code { n } } const LIMIT: u16 = 10; }
mod limits { pub const TOP: i32 = 100; pub const SMALL: i32 = 1 + 2; }
fn letter(c: u8) -> &'static str { match c { LOW..=HIGH => "low", b'A'..=b'Z' => "up", b'0'.. => "after0", ..=9 => "ctl", _ => "?" } }
fn flag(n: u32) -> i32 { match n { ALIAS => 1, 0 => 2, _ => 3 } }
fn name(s: &str) -> i32 { match s { NAME => 1, "a\0b" => 2, _ => 3 } }
fn raw(b: &[u8]) -> i32 { match b { RAW => 1, b"x\0y" => 2, [1, ..] => 4, b"" => 5, _ => 3 } }
fn pair(p: (i32, bool)) -> i32 { match p { PAIR => 1, (_, ON) => 2, _ => 3 } }
fn color(c: Color) -> i32 { match c { BEST => 1, DARK => 2, Color::Red => 3, _ => 4 } }
fn code(c: Code) -> i32 { match c { Code::NOT_FOUND => 1, Code::OK => 2, _ => 3 } }
fn num(n: i32) -> i32 { match n { limits::TOP => 1, limits::SMALL => 2, i32::MIN..=-1 => 3, i32::MAX => 4, _ => 5 } }
fn small(n: u16) -> bool { matches!(n, 1..=Code::LIMIT) }
fn list(v: [i32; 2]) -> i32 { match v { LIST => 1, [_, 9] => 2, _ => 3 } }
fn half(x: f64) -> i32 { match x { HALF => 1, 1.5 => 2, -2.5 => 3, _ => 4 } }
fn opt(o: Option<i64>) -> i32 { match o { Some(NEG) => 1, Some(..=0) => 2, None => 3, Some(_) => 4 } }
fn main() {
    println!("{} {} {} {} {}", letter(b'c'), letter(b'C'), letter(b'~'), letter(3), letter(b' '));
    println!("{} {} {}", flag(8), flag(0), flag(9)); println!("{} {} {}", name("nm"), name("a\0b"), name("a"));
    println!("{} {} {} {} {}", raw(b"raw"), raw(b"x\0y"), raw(&[1, 2]), raw(&[]), raw(b"x"));
    println!("{} {} {}", pair((4, true)), pair((5, true)), pair((4, false)));
    println!("{} {} {} {}", color(Color::Green), color(Color::Rgb(0, 0, 0)), color(Color::Red), color(Color::Rgb(1, 0, 0)));
    println!("{} {} {}", code(Code { n: 404 }), code(Code { n: 200 }), code(Code { n: 1 }));
    println!("{} {} {} {} {}", num(100), num(3), num(-7), num(i32::MAX), num(6)); println!("{} {} {}", small(1), small(10), small(11));
    println!("{} {} {}", list([1, 2]), list([5, 9]), list([0, 0])); println!("{} {} {} {}", half(0.5), half(1.5), half(-2.5), half(0.0));
    println!("{} {} {} {}", opt(Some(-5)), opt(Some(-1)), opt(None), opt(Some(1)));
}
