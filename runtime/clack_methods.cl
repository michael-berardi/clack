// The methods that numbers, texts, characters, lists, `Option` and `Result` have in Rust and that the compiler has no code of its own
// for. This text is compiled into the compiler and read by a program that calls one of these by name (compiler/parser.c, sema.c); only
// what the program calls goes any further. Every item starts in the first column, and what ends in `__` is not for programs.

extern "C" {
    #[axiom] fn clack_std_pure_ascii(s: &str, upper: bool) -> String;
    #[axiom] fn clack_std_pure_same_ascii(a: &str, b: &str) -> bool;
    #[axiom] fn clack_std_pure_find(s: &str, what: &str, set: bool, from: usize, len: &mut usize) -> i64;
    #[axiom] fn clack_std_pure_rfind(s: &str, what: &str, set: bool, to: usize, len: &mut usize) -> i64;
    #[axiom] fn clack_std_pure_char_at(s: &str, at: usize, len: &mut usize) -> char;
    #[axiom] fn clack_std_pure_char_before(s: &str, at: usize, len: &mut usize) -> char;
    #[axiom] fn clack_std_pure_char_is(c: char, what: i64) -> bool;
    #[axiom] fn clack_std_pure_char_case(c: char, upper: bool) -> String;
    #[axiom] fn clack_std_pure_char_of(n: u32) -> char;
    #[axiom] fn clack_std_pure_bits(x: f64) -> u64;
    #[axiom] fn clack_std_pure_bits32(x: f32) -> u32;
    #[axiom] fn clack_std_pure_of_bits(n: u64) -> f64;
    #[axiom] fn clack_std_pure_of_bits32(n: u32) -> f32;
    #[axiom] fn clack_std_pure_math(x: f64, y: f64, what: i64) -> f64;
    #[axiom] fn clack_std_pure_fma(x: f64, y: f64, z: f64) -> f64;
    #[axiom] fn clack_std_pure_fma32(x: f32, y: f32, z: f32) -> f32;
}

// What a text can be searched for: a text, a character, or any of several characters.
trait Pat__ { fn pat__(&self) -> String; fn set__(&self) -> bool { false } }
impl Pat__ for String { fn pat__(&self) -> String { self.to_string() } }
impl Pat__ for char { fn pat__(&self) -> String { self.to_string() } }
impl Pat__ for Vec<char> { fn pat__(&self) -> String { let mut s = String::new(); for c in self { s.push(*c); } s } fn set__(&self) -> bool { true } }
impl<P: Pat__> Pat__ for &P { fn pat__(&self) -> String { (**self).pat__() } fn set__(&self) -> bool { (**self).set__() } }

impl String {
    pub fn to_ascii_lowercase(&self) -> String { clack_std_pure_ascii(self, false) }
    pub fn to_ascii_uppercase(&self) -> String { clack_std_pure_ascii(self, true) }
    pub fn make_ascii_lowercase(&mut self) { let s = clack_std_pure_ascii(self, false); *self = s; }
    pub fn make_ascii_uppercase(&mut self) { let s = clack_std_pure_ascii(self, true); *self = s; }
    pub fn eq_ignore_ascii_case(&self, other: &str) -> bool { clack_std_pure_same_ascii(self, other) }
    pub fn to_owned(&self) -> String { self.to_string() }
    pub fn into_owned(self) -> String { self }
    pub fn into_string(self) -> String { self }
    pub fn as_mut_str(&mut self) -> &mut String { self }
    pub fn into_bytes(self) -> Vec<u8> { let mut v = Vec::with_capacity(self.len()); for b in self.as_bytes() { v.push(b); } v }
    pub fn is_ascii(&self) -> bool { for b in self.as_bytes() { if b >= 128 { return false; } } true }
    pub fn is_char_boundary(&self, at: usize) -> bool { if at == 0 || at == self.len() { return true; } if at > self.len() { return false; } let b = self.as_bytes()[at]; b < 128 || b >= 192 }
    pub fn strip_prefix<P: Pat__>(&self, p: P) -> Option<&str> { let mut n = 0; if clack_std_pure_find(self, &p.pat__(), p.set__(), 0, &mut n) == 0 { Some(&self[n..]) } else { None } }
    pub fn strip_suffix<P: Pat__>(&self, p: P) -> Option<&str> { let mut n = 0; let at = clack_std_pure_rfind(self, &p.pat__(), p.set__(), self.len(), &mut n); if at >= 0 && at as usize + n == self.len() { Some(&self[..at as usize]) } else { None } }
    pub fn split_once<P: Pat__>(&self, p: P) -> Option<(&str, &str)> { let mut n = 0; let at = clack_std_pure_find(self, &p.pat__(), p.set__(), 0, &mut n); if at < 0 { None } else { Some((&self[..at as usize], &self[at as usize + n..])) } }
    pub fn rsplit_once<P: Pat__>(&self, p: P) -> Option<(&str, &str)> { let mut n = 0; let at = clack_std_pure_rfind(self, &p.pat__(), p.set__(), self.len(), &mut n); if at < 0 { None } else { Some((&self[..at as usize], &self[at as usize + n..])) } }
    pub fn split_at(&self, at: usize) -> (&str, &str) { (&self[..at], &self[at..]) }
    pub fn splitn<P: Pat__>(&self, most: usize, p: P) -> Vec<&str> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<&str> = Vec::new(); let mut from = 0; let mut n = 0;
        if most == 0 { return out; }
        while out.len() + 1 < most { let at = clack_std_pure_find(self, &what, set, from, &mut n); if at < 0 { break; } out.push(&self[from..at as usize]); from = at as usize + n; }
        out.push(&self[from..]); out
    }
    pub fn rsplitn<P: Pat__>(&self, most: usize, p: P) -> Vec<&str> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<&str> = Vec::new(); let mut to = self.len(); let mut n = 0;
        if most == 0 { return out; }
        while out.len() + 1 < most { let at = clack_std_pure_rfind(self, &what, set, to, &mut n); if at < 0 { break; } out.push(&self[at as usize + n..to]); to = at as usize; }
        out.push(&self[..to]); out
    }
    pub fn rsplit<P: Pat__>(&self, p: P) -> Vec<&str> { self.rsplitn(self.len() + 2, p) }
    pub fn split_terminator<P: Pat__>(&self, p: P) -> Vec<&str> { let mut all = self.splitn(self.len() + 2, p); if all[all.len() - 1].len() == 0 { all.pop(); } all }
    pub fn split_inclusive<P: Pat__>(&self, p: P) -> Vec<&str> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<&str> = Vec::new(); let mut from = 0; let mut n = 0;
        loop { let at = clack_std_pure_find(self, &what, set, from, &mut n); if at < 0 { break; } out.push(&self[from..at as usize + n]); from = at as usize + n; }
        if from < self.len() { out.push(&self[from..]); } out
    }
    pub fn split_whitespace(&self) -> Vec<&str> { self.words__(10) }
    pub fn split_ascii_whitespace(&self) -> Vec<&str> { self.words__(11) }
    fn words__(&self, space: i64) -> Vec<&str> {
        let mut out: Vec<&str> = Vec::new(); let mut from = 0; let mut at = 0; let mut n = 0;
        while at < self.len() { if clack_std_pure_char_is(clack_std_pure_char_at(self, at, &mut n), space) { if at > from { out.push(&self[from..at]); } from = at + n; } at += n; }
        if at > from { out.push(&self[from..]); } out
    }
    fn skip__(&self) -> usize { let mut at = 0; let mut n = 0; while at < self.len() && clack_std_pure_char_is(clack_std_pure_char_at(self, at, &mut n), 10) { at += n; } at }
    fn skip_back__(&self) -> usize { let mut to = self.len(); let mut n = 0; while to > 0 && clack_std_pure_char_is(clack_std_pure_char_before(self, to, &mut n), 10) { to -= n; } to }
    pub fn trim_start(&self) -> &str { &self[self.skip__()..] }
    pub fn trim_end(&self) -> &str { &self[..self.skip_back__()] }
    fn from__(&self, what: &str, set: bool) -> usize { let mut from = 0; let mut n = 0; while from < self.len() && what.len() > 0 && clack_std_pure_find(&self[from..], what, set, 0, &mut n) == 0 { from += n; } from }
    fn to__(&self, what: &str, set: bool, from: usize) -> usize {
        let mut to = self.len(); let mut n = 0;
        while to > from && what.len() > 0 { let at = clack_std_pure_rfind(self, what, set, to, &mut n); if at < from as i64 || at as usize + n != to { break; } to = at as usize; }
        to
    }
    pub fn trim_start_matches<P: Pat__>(&self, p: P) -> &str { &self[self.from__(&p.pat__(), p.set__())..] }
    pub fn trim_end_matches<P: Pat__>(&self, p: P) -> &str { &self[..self.to__(&p.pat__(), p.set__(), 0)] }
    pub fn trim_matches<P: Pat__>(&self, p: P) -> &str { let what = p.pat__(); let from = self.from__(&what, p.set__()); &self[from..self.to__(&what, p.set__(), from)] }
    pub fn char_indices(&self) -> Vec<(usize, char)> { let mut out = Vec::new(); let mut at = 0; let mut n = 0; while at < self.len() { let c = clack_std_pure_char_at(self, at, &mut n); out.push((at, c)); at += n; } out }
    pub fn matches<P: Pat__>(&self, p: P) -> Vec<&str> { let mut out: Vec<&str> = Vec::new(); for (at, s) in self.match_indices(p) { out.push(s); } out }
    pub fn match_indices<P: Pat__>(&self, p: P) -> Vec<(usize, &str)> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<(usize, &str)> = Vec::new(); let mut from = 0; let mut n = 0;
        loop { let at = clack_std_pure_find(self, &what, set, from, &mut n); if at < 0 { break; } out.push((at as usize, &self[at as usize..at as usize + n])); from = at as usize + n; }
        out
    }
    pub fn get__(&self, from: usize, end: usize, over: usize) -> Option<&str> { let to = if over > 1 { self.len() } else { end + over }; if from > to || !self.is_char_boundary(from) || !self.is_char_boundary(to) { None } else { Some(&self[from..to]) } }
    pub fn drain__(&mut self, from: usize, end: usize, over: usize) -> String { let to = if over > 1 { self.len() } else { end + over }; let out = self[from..to].to_string(); let s = format!("{}{}", &self[..from], &self[to..]); *self = s; out }
    pub fn replace_range__(&mut self, from: usize, end: usize, over: usize, with: &str) { let to = if over > 1 { self.len() } else { end + over }; let s = format!("{}{}{}", &self[..from], with, &self[to..]); *self = s; }
    pub fn repeat(&self, n: usize) -> String { let mut s = String::new(); for _ in 0..n { s.push_str(self); } s }
    pub fn replacen<P: Pat__>(&self, p: P, with: &str, most: usize) -> String { let parts = self.splitn(most + 1, p); parts.join(with) }
    pub fn truncate(&mut self, n: usize) { if n < self.len() { let s = self[..n].to_string(); *self = s; } }
    pub fn pop(&mut self) -> Option<char> { if self.len() == 0 { return None; } let mut n = 0; let c = clack_std_pure_char_before(self, self.len(), &mut n); let to = self.len() - n; self.truncate(to); Some(c) }
    pub fn remove(&mut self, at: usize) -> char { let mut n = 0; let c = clack_std_pure_char_at(self, at, &mut n); let s = format!("{}{}", &self[..at], &self[at + n..]); *self = s; c }
    pub fn insert(&mut self, at: usize, c: char) { let s = format!("{}{}{}", &self[..at], c, &self[at..]); *self = s; }
    pub fn insert_str(&mut self, at: usize, t: &str) { let s = format!("{}{}{}", &self[..at], t, &self[at..]); *self = s; }
    pub fn split_off(&mut self, at: usize) -> String { let rest = self[at..].to_string(); self.truncate(at); rest }
    pub fn as_deref(&self) -> &str { self }
}

#[derive(Clone, PartialEq, Eq)] pub struct TryFromIntError { kind: IntErrorKind }
impl Display for TryFromIntError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("out of range integral type conversion attempted") } }
impl Debug for TryFromIntError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("TryFromIntError({:?})", self.kind)) } }
impl Error for TryFromIntError {}
pub trait TryFrom<T> { type Error; fn try_from(value: T) -> Result<Self, Self::Error>; }
pub trait TryInto<T> { type Error; fn try_into(self) -> Result<T, Self::Error>; }
impl<T, U: TryFrom<T>> TryInto<U> for T { type Error = <U as TryFrom<T>>::Error; fn try_into(self) -> Result<U, Self::Error> { TryFrom::try_from(self) } }
impl<N: Int__, M: Int__> TryFrom<M> for N { type Error = TryFromIntError; fn try_from(x: M) -> Result<N, TryFromIntError> { let r = x as N; if r as M == x && (r < 0) == (x < 0) { Ok(r) } else { Err(TryFromIntError { kind: if x < 0 { IntErrorKind::NegOverflow } else { IntErrorKind::PosOverflow } }) } } }

impl char {
    pub fn is_ascii(&self) -> bool { (*self as u32) < 128 }
    pub fn is_ascii_digit(&self) -> bool { *self >= '0' && *self <= '9' }
    pub fn is_ascii_hexdigit(&self) -> bool { self.to_digit(16).is_some() }
    pub fn is_ascii_uppercase(&self) -> bool { *self >= 'A' && *self <= 'Z' }
    pub fn is_ascii_lowercase(&self) -> bool { *self >= 'a' && *self <= 'z' }
    pub fn is_ascii_alphabetic(&self) -> bool { self.is_ascii_uppercase() || self.is_ascii_lowercase() }
    pub fn is_ascii_alphanumeric(&self) -> bool { self.is_ascii_alphabetic() || self.is_ascii_digit() }
    pub fn is_ascii_whitespace(&self) -> bool { clack_std_pure_char_is(*self, 11) }
    pub fn is_ascii_control(&self) -> bool { (*self as u32) < 32 || *self as u32 == 127 }
    pub fn is_ascii_graphic(&self) -> bool { *self as u32 > 32 && (*self as u32) < 127 }
    pub fn is_ascii_punctuation(&self) -> bool { self.is_ascii_graphic() && !self.is_ascii_alphanumeric() }
    pub fn is_alphabetic(self) -> bool { clack_std_pure_char_is(self, 1) }
    pub fn is_numeric(self) -> bool { clack_std_pure_char_is(self, 2) }
    pub fn is_alphanumeric(self) -> bool { clack_std_pure_char_is(self, 1) || clack_std_pure_char_is(self, 2) }
    pub fn is_uppercase(self) -> bool { clack_std_pure_char_is(self, 3) }
    pub fn is_lowercase(self) -> bool { clack_std_pure_char_is(self, 4) }
    pub fn is_whitespace(self) -> bool { clack_std_pure_char_is(self, 10) }
    pub fn is_control(self) -> bool { let n = self as u32; n < 32 || (n >= 127 && n < 160) }
    pub fn is_digit(self, base: u32) -> bool { self.to_digit(base).is_some() }
    pub fn to_digit(self, base: u32) -> Option<u32> {
        let n = self as u32;
        let d = if n >= 48 && n <= 57 { n - 48 } else if n >= 97 && n <= 122 { n - 87 } else if n >= 65 && n <= 90 { n - 55 } else { 99 };
        if d < base { Some(d) } else { None }
    }
    pub fn to_ascii_lowercase(&self) -> char { if self.is_ascii_uppercase() { clack_std_pure_char_of(*self as u32 + 32) } else { *self } }
    pub fn to_ascii_uppercase(&self) -> char { if self.is_ascii_lowercase() { clack_std_pure_char_of(*self as u32 - 32) } else { *self } }
    pub fn to_lowercase(self) -> String { clack_std_pure_char_case(self, false) }
    pub fn to_uppercase(self) -> String { clack_std_pure_char_case(self, true) }
    pub fn eq_ignore_ascii_case(&self, other: &char) -> bool { self.to_ascii_lowercase() == other.to_ascii_lowercase() }
    pub fn len_utf8(self) -> usize { let n = self as u32; if n < 0x80 { 1 } else if n < 0x800 { 2 } else if n < 0x10000 { 3 } else { 4 } }
    pub fn len_utf16(self) -> usize { if (self as u32) < 0x10000 { 1 } else { 2 } }
    pub fn from_u32(n: u32) -> Option<char> { if n > 0x10FFFF || (n >= 0xD800 && n < 0xE000) { None } else { Some(clack_std_pure_char_of(n)) } }
    pub fn from_digit(n: u32, base: u32) -> Option<char> { if n >= base { None } else if n < 10 { Some(clack_std_pure_char_of(48 + n)) } else { Some(clack_std_pure_char_of(87 + n)) } }
}

impl<N: Int__> N {
    pub fn from_str_radix(s: &str, base: u32) -> Result<N, ParseIntError> {
        let b = s.as_bytes(); let mut i = 0; let mut r: N = 0; let by = base as N;
        if b.len() == 0 { return Err(ParseIntError { kind: IntErrorKind::Empty }); }
        let minus = b[0] == 45 && N::MIN < 0; if (b[0] == 43 || minus) && b.len() > 1 { i = 1; }
        while i < b.len() {
            let d = match (b[i] as char).to_digit(base) { Some(d) => d as N, None => { return Err(ParseIntError { kind: IntErrorKind::InvalidDigit }); } };
            let next = match r.checked_mul(by) { Some(x) => if minus { x.checked_sub(d) } else { x.checked_add(d) }, None => None };
            match next { Some(x) => { r = x; } None => { return Err(ParseIntError { kind: if minus { IntErrorKind::NegOverflow } else { IntErrorKind::PosOverflow } }); } }
            i += 1;
        }
        Ok(r)
    }
    pub fn checked_add(self, x: N) -> Option<N> { let r = self.wrapping_add(x); if (x > 0 && r < self) || (x < 0 && r > self) { None } else { Some(r) } }
    pub fn checked_sub(self, x: N) -> Option<N> { let r = self.wrapping_sub(x); if (x > 0 && r > self) || (x < 0 && r < self) { None } else { Some(r) } }
    pub fn checked_mul(self, x: N) -> Option<N> {
        if self == 0 || x == 0 { return Some(0); }
        if N::MIN < 0 && ((x < 0 && x.wrapping_add(1) == 0 && self == N::MIN) || (self < 0 && self.wrapping_add(1) == 0 && x == N::MIN)) { return None; }
        let r = self.wrapping_mul(x); if r / x == self { Some(r) } else { None }
    }
    pub fn checked_div(self, x: N) -> Option<N> { if x == 0 || (self < 0 && self == N::MIN && x.wrapping_add(1) == 0) { None } else { Some(self / x) } }
    pub fn checked_rem(self, x: N) -> Option<N> { if x == 0 || (self < 0 && self == N::MIN && x.wrapping_add(1) == 0) { None } else { Some(self % x) } }
    pub fn checked_neg(self) -> Option<N> { let zero: N = 0; zero.checked_sub(self) }
    pub fn checked_abs(self) -> Option<N> { if self < 0 { self.checked_neg() } else { Some(self) } }
    pub fn checked_pow(self, n: u32) -> Option<N> { let mut r: N = 1; let mut i = 0; while i < n { match r.checked_mul(self) { Some(x) => { r = x; } None => { return None; } } i += 1; } Some(r) }
    pub fn saturating_add(self, x: N) -> N { match self.checked_add(x) { Some(r) => r, None => if x < 0 { N::MIN } else { N::MAX } } }
    pub fn saturating_sub(self, x: N) -> N { match self.checked_sub(x) { Some(r) => r, None => if x < 0 { N::MAX } else { N::MIN } } }
    pub fn saturating_mul(self, x: N) -> N { match self.checked_mul(x) { Some(r) => r, None => if (self < 0) != (x < 0) { N::MIN } else { N::MAX } } }
    pub fn saturating_pow(self, n: u32) -> N { match self.checked_pow(n) { Some(r) => r, None => if self < 0 && n % 2 == 1 { N::MIN } else { N::MAX } } }
    pub fn overflowing_add(self, x: N) -> (N, bool) { (self.wrapping_add(x), self.checked_add(x).is_none()) }
    pub fn overflowing_sub(self, x: N) -> (N, bool) { (self.wrapping_sub(x), self.checked_sub(x).is_none()) }
    pub fn overflowing_mul(self, x: N) -> (N, bool) { (self.wrapping_mul(x), self.checked_mul(x).is_none()) }
    pub fn abs_diff(self, x: N) -> <N as Unsigned__>::Of { if self < x { x.wrapping_sub(self) as <N as Unsigned__>::Of } else { self.wrapping_sub(x) as <N as Unsigned__>::Of } }
    pub fn unsigned_abs(self) -> <N as Unsigned__>::Of { if self < 0 { let zero: N = 0; zero.wrapping_sub(self) as <N as Unsigned__>::Of } else { self as <N as Unsigned__>::Of } }
    pub fn rem_euclid(self, x: N) -> N { let r = self % x; if r < 0 { if x < 0 { r.wrapping_sub(x) } else { r + x } } else { r } }
    pub fn div_euclid(self, x: N) -> N { let q = self / x; if self % x < 0 { if x > 0 { q - 1 } else { q + 1 } } else { q } }
    pub fn div_ceil(self, x: N) -> N { let q = self / x; if self % x > 0 { q + 1 } else { q } }
    pub fn next_multiple_of(self, x: N) -> N { let r = self % x; if r == 0 { self } else { self + (x - r) } }
    pub fn bits__(self) -> u32 { let mut n = 8; let mut top = N::MAX; while top > 127 && top != 255 { top = top / 256; n += 8; } n }
    pub fn count_ones(self) -> u32 { let mut n = 0; let mut i = 0; while i < self.bits__() { if (self >> i) & 1 == 1 { n += 1; } i += 1; } n }
    pub fn count_zeros(self) -> u32 { self.bits__() - self.count_ones() }
    pub fn leading_zeros(self) -> u32 { let all = self.bits__(); let mut n = 0; while n < all && (self >> (all - 1 - n)) & 1 == 0 { n += 1; } n }
    pub fn trailing_zeros(self) -> u32 { let all = self.bits__(); let mut n = 0; while n < all && (self >> n) & 1 == 0 { n += 1; } n }
    pub fn is_power_of_two(self) -> bool { self > 0 && self & (self - 1) == 0 }
    pub fn next_power_of_two(self) -> N { let mut p: N = 1; while p < self { p = p * 2; } p }
    pub fn signum(self) -> N { if self > 0 { 1 } else if self == 0 { 0 } else { let zero: N = 0; zero.wrapping_sub(1) } }
    pub fn is_negative(self) -> bool { self < 0 }
    pub fn is_positive(self) -> bool { self > 0 }
    pub fn wrapping_shl(self, n: u32) -> N { self << (n % self.bits__()) }
    pub fn wrapping_shr(self, n: u32) -> N { self >> (n % self.bits__()) }
    pub fn rotate_left(self, n: u32) -> N { let b = self.to_le_bytes(); let all = self.bits__(); let by = n % all; let mut out: Vec<u8> = Vec::new(); for _ in 0..b.len() { out.push(0); } let mut i = 0; while i < all { if (b[(i / 8) as usize] >> (i % 8)) & 1 == 1 { let to = (i + by) % all; out[(to / 8) as usize] = out[(to / 8) as usize] | (1u8 << (to % 8)); } i += 1; } N::from_le_bytes(out) }
    pub fn rotate_right(self, n: u32) -> N { let all = self.bits__(); self.rotate_left(all - n % all) }
    pub fn swap_bytes(self) -> N { N::from_le_bytes(self.to_be_bytes()) }
    pub fn to_be(self) -> N { self.swap_bytes() }
    pub fn to_le(self) -> N { self }
    pub fn to_le_bytes(self) -> Vec<u8> { let mut out: Vec<u8> = Vec::new(); let mut i = 0; while i < self.bits__() { out.push(((self >> i) & 255) as u8); i += 8; } out }
    pub fn to_ne_bytes(self) -> Vec<u8> { self.to_le_bytes() }
    pub fn to_be_bytes(self) -> Vec<u8> { let mut out = self.to_le_bytes(); out.reverse(); out }
    pub fn from_le_bytes(b: Vec<u8>) -> N { let mut r: N = 0; let mut i = 0; while i < b.len() { r = r | ((b[i] as N) << (8 * i as u32)); i += 1; } r }
    pub fn from_ne_bytes(b: Vec<u8>) -> N { N::from_le_bytes(b) }
    pub fn from_be_bytes(b: Vec<u8>) -> N { let mut r: N = 0; let mut i = 0; while i < b.len() { r = r | ((b[b.len() - 1 - i] as N) << (8 * i as u32)); i += 1; } r }
    pub fn isqrt(self) -> N { let mut x = clack_std_pure_math(self as f64, 0.0, 0) as N; while x > 0 && x > self / x { x = x - 1; } while x + 1 <= self / (x + 1) { x = x + 1; } x }
    pub fn ilog2(self) -> u32 { self.bits__() - 1 - self.leading_zeros() }
    pub fn ilog10(self) -> u32 { let mut n = 0; let mut x = self; while x > 9 { x = x / 10; n += 1; } n }
}
trait Unsigned__ { type Of; }
impl Unsigned__ for i8 { type Of = u8; }
impl Unsigned__ for i16 { type Of = u16; }
impl Unsigned__ for i32 { type Of = u32; }
impl Unsigned__ for i64 { type Of = u64; }
impl Unsigned__ for i128 { type Of = u128; }
impl Unsigned__ for isize { type Of = usize; }
impl Unsigned__ for u8 { type Of = u8; }
impl Unsigned__ for u16 { type Of = u16; }
impl Unsigned__ for u32 { type Of = u32; }
impl Unsigned__ for u64 { type Of = u64; }
impl Unsigned__ for u128 { type Of = u128; }
impl Unsigned__ for usize { type Of = usize; }

impl u8 {
    pub fn char__(self) -> char { clack_std_pure_char_of(self as u32) }
    pub fn is_ascii(&self) -> bool { *self < 128 }
    pub fn is_ascii_digit(&self) -> bool { *self >= 48 && *self <= 57 }
    pub fn is_ascii_hexdigit(&self) -> bool { self.char__().is_ascii_hexdigit() }
    pub fn is_ascii_uppercase(&self) -> bool { *self >= 65 && *self <= 90 }
    pub fn is_ascii_lowercase(&self) -> bool { *self >= 97 && *self <= 122 }
    pub fn is_ascii_alphabetic(&self) -> bool { self.is_ascii_uppercase() || self.is_ascii_lowercase() }
    pub fn is_ascii_alphanumeric(&self) -> bool { self.is_ascii_alphabetic() || self.is_ascii_digit() }
    pub fn is_ascii_whitespace(&self) -> bool { *self == 32 || *self == 9 || *self == 10 || *self == 12 || *self == 13 }
    pub fn is_ascii_control(&self) -> bool { *self < 32 || *self == 127 }
    pub fn is_ascii_graphic(&self) -> bool { *self > 32 && *self < 127 }
    pub fn is_ascii_punctuation(&self) -> bool { self.is_ascii_graphic() && !self.is_ascii_alphanumeric() }
    pub fn to_ascii_lowercase(&self) -> u8 { if self.is_ascii_uppercase() { *self + 32 } else { *self } }
    pub fn to_ascii_uppercase(&self) -> u8 { if self.is_ascii_lowercase() { *self - 32 } else { *self } }
    pub fn eq_ignore_ascii_case(&self, other: &u8) -> bool { self.to_ascii_lowercase() == other.to_ascii_lowercase() }
}

impl<N: Float__> N {
    pub fn fract(self) -> N { self - self.trunc() }
    pub fn signum(self) -> N { if self.is_nan() { self } else if self.is_sign_negative() { 0.0 - 1.0 } else { 1.0 } }
    pub fn copysign(self, x: N) -> N { if self.is_sign_negative() == x.is_sign_negative() { self } else { -self } }
    pub fn is_sign_negative(self) -> bool { clack_std_pure_bits(self as f64) >> 63 == 1 }
    pub fn is_sign_positive(self) -> bool { !self.is_sign_negative() }
    pub fn is_infinite(self) -> bool { !self.is_nan() && !self.is_finite() }
    pub fn recip(self) -> N { 1.0 / self }
    pub fn to_radians(self) -> N { self * (3.14159265358979323846264338327950288 / 180.0) }
    pub fn to_degrees(self) -> N { self * (180.0 / 3.14159265358979323846264338327950288) }
    pub fn log10(self) -> N { clack_std_pure_math(self as f64, 0.0, 1) as N }
    pub fn log2(self) -> N { clack_std_pure_math(self as f64, 0.0, 2) as N }
    pub fn log(self, base: N) -> N { self.ln() / base.ln() }
    pub fn ln_1p(self) -> N { clack_std_pure_math(self as f64, 0.0, 3) as N }
    pub fn exp_m1(self) -> N { clack_std_pure_math(self as f64, 0.0, 4) as N }
    pub fn exp2(self) -> N { clack_std_pure_math(self as f64, 0.0, 5) as N }
    pub fn cbrt(self) -> N { clack_std_pure_math(self as f64, 0.0, 6) as N }
    pub fn asin(self) -> N { clack_std_pure_math(self as f64, 0.0, 7) as N }
    pub fn acos(self) -> N { clack_std_pure_math(self as f64, 0.0, 8) as N }
    pub fn atan(self) -> N { clack_std_pure_math(self as f64, 0.0, 9) as N }
    pub fn sinh(self) -> N { clack_std_pure_math(self as f64, 0.0, 10) as N }
    pub fn cosh(self) -> N { clack_std_pure_math(self as f64, 0.0, 11) as N }
    pub fn tanh(self) -> N { clack_std_pure_math(self as f64, 0.0, 12) as N }
    pub fn atan2(self, x: N) -> N { clack_std_pure_math(self as f64, x as f64, 13) as N }
    pub fn hypot(self, x: N) -> N { clack_std_pure_math(self as f64, x as f64, 14) as N }
    pub fn sin_cos(self) -> (N, N) { (self.sin(), self.cos()) }
    pub fn rem_euclid(self, x: N) -> N { let r = self % x; if r < 0.0 { r + x.abs() } else { r } }
    pub fn total_cmp(&self, x: &N) -> Ordering {
        let a = clack_std_pure_bits(*self as f64) as i64; let b = clack_std_pure_bits(*x as f64) as i64;
        let a = if a < 0 { a ^ 0x7fffffffffffffff } else { a }; let b = if b < 0 { b ^ 0x7fffffffffffffff } else { b };
        if a < b { Ordering::Less } else if a > b { Ordering::Greater } else { Ordering::Equal }
    }
}
impl f64 {
    pub fn mul_add(self, a: f64, b: f64) -> f64 { clack_std_pure_fma(self, a, b) }
    pub fn to_bits(self) -> u64 { clack_std_pure_bits(self) }
    pub fn from_bits(n: u64) -> f64 { clack_std_pure_of_bits(n) }
    pub fn to_le_bytes(self) -> Vec<u8> { self.to_bits().to_le_bytes() }
    pub fn to_be_bytes(self) -> Vec<u8> { self.to_bits().to_be_bytes() }
    pub fn from_le_bytes(b: Vec<u8>) -> f64 { clack_std_pure_of_bits(u64::from_le_bytes(b)) }
}
impl f32 {
    pub fn mul_add(self, a: f32, b: f32) -> f32 { clack_std_pure_fma32(self, a, b) }
    pub fn to_bits(self) -> u32 { clack_std_pure_bits32(self) }
    pub fn from_bits(n: u32) -> f32 { clack_std_pure_of_bits32(n) }
    pub fn to_le_bytes(self) -> Vec<u8> { self.to_bits().to_le_bytes() }
    pub fn to_be_bytes(self) -> Vec<u8> { self.to_bits().to_be_bytes() }
    pub fn from_le_bytes(b: Vec<u8>) -> f32 { clack_std_pure_of_bits32(u32::from_le_bytes(b)) }
}

impl bool {
    pub fn then_some<T>(self, x: T) -> Option<T> { if self { Some(x) } else { None } }
}

trait Grow__ { fn grow__(&self, s: &mut String); }
impl Grow__ for char { fn grow__(&self, s: &mut String) { s.push(*self); } }
impl Grow__ for String { fn grow__(&self, s: &mut String) { s.push_str(self); } }
impl<P: Grow__> Grow__ for &P { fn grow__(&self, s: &mut String) { (**self).grow__(s); } }
impl String { pub fn extend<P: Grow__>(&mut self, more: Vec<P>) { for x in more { x.grow__(self); } } }

impl<T> Vec<T> {
    pub fn as_slice(&self) -> &Vec<T> { self }
    pub fn as_mut_slice(&mut self) -> &mut Vec<T> { self }
    pub fn into_boxed_slice(self) -> Vec<T> { self }
    pub fn into_vec(self) -> Vec<T> { self }
    pub fn split_off(&mut self, at: usize) -> Vec<T> { if at > self.len() { panic!("`at` split index (is {}) should be <= len (is {})", at, self.len()); } let mut out: Vec<T> = Vec::with_capacity(self.len() - at); while self.len() > at { match self.pop() { Some(x) => { out.push(x); } None => {} } } out.reverse(); out }
    pub fn drain__(&mut self, from: usize, end: usize, over: usize) -> Vec<T> { let to = if over > 1 { self.len() } else { end + over }; if to > self.len() || from > to { panic!("range {}..{} out of range for slice of length {}", from, to, self.len()); } let mut rest = self.split_off(to); let out = self.split_off(from); self.append(&mut rest); out }
    pub fn splice__(&mut self, from: usize, end: usize, over: usize, with: Vec<T>) -> Vec<T> { let to = if over > 1 { self.len() } else { end + over }; let mut rest = self.split_off(to); let out = self.split_off(from); let mut with = with; self.append(&mut with); self.append(&mut rest); out }
    pub fn split_first(&self) -> Option<(&T, Vec<T>)> { if self.len() == 0 { None } else { Some((&self[0], self[1..])) } }
    pub fn split_last(&self) -> Option<(&T, Vec<T>)> { let n = self.len(); if n == 0 { None } else { Some((&self[n - 1], self[..n - 1])) } }
    pub fn split_at(&self, at: usize) -> (Vec<T>, Vec<T>) { (self[..at], self[at..]) }
    pub fn get__(&self, from: usize, end: usize, over: usize) -> Option<Vec<T>> { let to = if over > 1 { self.len() } else { end + over }; if from > to || to > self.len() { None } else { Some(self[from..to]) } }
    pub fn windows(&self, n: usize) -> Vec<Vec<T>> { let mut out: Vec<Vec<T>> = Vec::new(); let mut i = 0; while i + n <= self.len() { out.push(self[i..i + n]); i += 1; } out }
    pub fn chunks(&self, n: usize) -> Vec<Vec<T>> { let mut out: Vec<Vec<T>> = Vec::new(); let mut i = 0; while i < self.len() { let to = if i + n < self.len() { i + n } else { self.len() }; out.push(self[i..to]); i = to; } out }
    pub fn chunks_exact(&self, n: usize) -> Vec<Vec<T>> { let mut out: Vec<Vec<T>> = Vec::new(); let mut i = 0; while i + n <= self.len() { out.push(self[i..i + n]); i += n; } out }
    pub fn rotate_left(&mut self, n: usize) { let mut rest = self.split_off(n); rest.append(self); *self = rest; }
    pub fn rotate_right(&mut self, n: usize) { let at = self.len() - n; self.rotate_left(at); }
}
impl<T: Clone> Vec<T> {
    pub fn to_vec(&self) -> Vec<T> { self[..] }
    pub fn to_owned(&self) -> Vec<T> { self[..] }
    pub fn into_owned(self) -> Vec<T> { self }
    pub fn extend_from_slice(&mut self, more: &[T]) { for x in more { self.push(x.clone()); } }
    pub fn fill(&mut self, x: T) { let n = self.len(); for i in 0..n { self[i] = x.clone(); } }
    pub fn copy_from_slice(&mut self, from: &[T]) { if from.len() != self.len() { panic!("copy_from_slice: source slice length ({}) does not match destination slice length ({})", from.len(), self.len()); } for i in 0..from.len() { self[i] = from[i].clone(); } }
    pub fn clone_from_slice(&mut self, from: &[T]) { self.copy_from_slice(from); }
    pub fn repeat(&self, n: usize) -> Vec<T> { let mut out = Vec::with_capacity(self.len() * n); for _ in 0..n { out.extend_from_slice(self); } out }
}
impl<T: PartialEq> Vec<T> {
    pub fn dedup(&mut self) { let mut i = 1; while i < self.len() { if self[i] == self[i - 1] { self.remove(i); } else { i += 1; } } }
    pub fn starts_with(&self, with: &[T]) -> bool { if with.len() > self.len() { return false; } for i in 0..with.len() { if self[i] != with[i] { return false; } } true }
    pub fn ends_with(&self, with: &[T]) -> bool { if with.len() > self.len() { return false; } let at = self.len() - with.len(); for i in 0..with.len() { if self[at + i] != with[i] { return false; } } true }
}
impl<T: Ord> Vec<T> {
    pub fn binary_search(&self, x: &T) -> Result<usize, usize> { let mut from = 0; let mut to = self.len(); while from < to { let mid = from + (to - from) / 2; match Ord::cmp(&self[mid], x) { Ordering::Equal => { return Ok(mid); } Ordering::Less => { from = mid + 1; } Ordering::Greater => { to = mid; } } } Err(from) }
}
impl<T: PartialOrd> Vec<T> {
    pub fn is_sorted(&self) -> bool { for i in 1..self.len() { match PartialOrd::partial_cmp(&self[i - 1], &self[i]) { Some(Ordering::Greater) => { return false; } None => { return false; } _ => {} } } true }
}
impl<T: Join__> Vec<T> { pub fn concat(&self) -> <T as Join__>::Out { Join__::all__(self) } }
trait Join__ { type Out; fn all__(v: &Vec<Self>) -> Self::Out; }
impl Join__ for String { type Out = String; fn all__(v: &Vec<String>) -> String { let mut s = String::new(); for x in v { s.push_str(x); } s } }
impl Join__ for &String { type Out = String; fn all__(v: &Vec<&String>) -> String { let mut s = String::new(); for x in v { s.push_str(x); } s } }
impl<T: Clone> Join__ for Vec<T> { type Out = Vec<T>; fn all__(v: &Vec<Vec<T>>) -> Vec<T> { let mut s: Vec<T> = Vec::new(); for x in v { s.extend_from_slice(x); } s } }

impl<T> Option<T> {
    pub fn ok_or<E>(self, e: E) -> Result<T, E> { match self { Some(x) => Ok(x), None => Err(e) } }
    pub fn or(self, x: Option<T>) -> Option<T> { match self { Some(y) => Some(y), None => x } }
    pub fn and<U>(self, x: Option<U>) -> Option<U> { match self { Some(_) => x, None => None } }
    pub fn xor(self, x: Option<T>) -> Option<T> { match self { Some(a) => match x { Some(_) => None, None => Some(a) }, None => x } }
    pub fn zip<U>(self, x: Option<U>) -> Option<(T, U)> { match self { Some(a) => match x { Some(b) => Some((a, b)), None => None }, None => None } }
    pub fn as_deref(&self) -> Option<&T> { match self { Some(x) => Some(x), None => None } }
    pub fn as_deref_mut(&mut self) -> Option<&mut T> { match self { Some(x) => Some(x), None => None } }
    pub fn as_slice(&self) -> Vec<&T> { let mut v = Vec::new(); match self { Some(x) => { v.push(x); } None => {} } v }
}
impl<T: Default> Option<T> { pub fn unwrap_or_default(self) -> T { match self { Some(x) => x, None => Default::default() } } }
impl<T: Clone> Option<&T> {
    pub fn cloned(self) -> Option<T> { match self { Some(x) => Some(x.clone()), None => None } }
    pub fn copied(self) -> Option<T> { match self { Some(x) => Some(x.clone()), None => None } }
}
impl<T> Option<Option<T>> { pub fn flatten(self) -> Option<T> { match self { Some(x) => x, None => None } } }
impl<T, E> Option<Result<T, E>> { pub fn transpose(self) -> Result<Option<T>, E> { match self { Some(Ok(x)) => Ok(Some(x)), Some(Err(e)) => Err(e), None => Ok(None) } } }

impl<T, E> Result<T, E> {
    pub fn ok(self) -> Option<T> { match self { Ok(x) => Some(x), Err(_) => None } }
    pub fn err(self) -> Option<E> { match self { Ok(_) => None, Err(e) => Some(e) } }
    pub fn or<F>(self, x: Result<T, F>) -> Result<T, F> { match self { Ok(y) => Ok(y), Err(_) => x } }
    pub fn and<U>(self, x: Result<U, E>) -> Result<U, E> { match self { Ok(_) => x, Err(e) => Err(e) } }
    pub fn as_ref(&self) -> Result<&T, &E> { match self { Ok(x) => Ok(x), Err(e) => Err(e) } }
    pub fn as_mut(&mut self) -> Result<&mut T, &mut E> { match self { Ok(x) => Ok(x), Err(e) => Err(e) } }
    pub fn as_deref(&self) -> Result<&T, &E> { match self { Ok(x) => Ok(x), Err(e) => Err(e) } }
}
impl<T: Debug, E> Result<T, E> { pub fn expect_err(self, s: &str) -> E { match self { Ok(x) => { panic!("{}: {:?}", s, x); } Err(e) => e } } }
impl<T: Default, E> Result<T, E> { pub fn unwrap_or_default(self) -> T { match self { Ok(x) => x, Err(_) => Default::default() } } }
impl<T, E> Result<Option<T>, E> { pub fn transpose(self) -> Option<Result<T, E>> { match self { Ok(Some(x)) => Some(Ok(x)), Ok(None) => None, Err(e) => Some(Err(e)) } } }
