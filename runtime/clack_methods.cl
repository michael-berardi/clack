// The methods that numbers, texts, characters, lists, `Option` and `Result` have in Rust and that the compiler has no code of its own
// for. This text is compiled into the compiler and read by a program that calls one of these by name (compiler/parser.c, sema.c); only
// what the program calls goes any further. Every item starts in the first column, and what ends in `__` is not for programs.

extern "C" {
    #[axiom] fn clack_bits_ones(x: u64) -> u32;
    #[axiom] fn clack_bits_above(x: u64) -> u32;
    #[axiom] fn clack_bits_below(x: u64) -> u32;
    #[axiom] fn clack_std_pure_ascii(s: &str, upper: bool) -> String;
    #[axiom] fn clack_std_pure_same_ascii(a: &str, b: &str) -> bool;
    #[axiom] fn clack_std_pure_room(s: &str) -> usize;
    #[axiom] fn clack_std_pure_kept(s: &str) -> &'static str;
    #[axiom] fn clack_str_escape_debug(s: &str) -> String;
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
    // of what a task that did not get to its end gives: tokio's JoinError
    pub fn is_cancelled(&self) -> bool { self == "task was cancelled" }
    pub fn is_panic(&self) -> bool { self.starts_with("task panicked: ") }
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
        if what.len() == 0 && !set {
            let mut at = 0;
            while out.len() + 1 < most { out.push(&self[from..at]); from = at; if at == self.len() { break; } clack_std_pure_char_at(self, at, &mut n); at += n; }
            out.push(&self[from..]); return out;
        }
        while out.len() + 1 < most { let at = clack_std_pure_find(self, &what, set, from, &mut n); if at < 0 { break; } out.push(&self[from..at as usize]); from = at as usize + n; }
        out.push(&self[from..]); out
    }
    pub fn rsplitn<P: Pat__>(&self, most: usize, p: P) -> Vec<&str> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<&str> = Vec::new(); let mut to = self.len(); let mut n = 0;
        if most == 0 { return out; }
        if what.len() == 0 && !set {
            let mut at = self.len();
            while out.len() + 1 < most { out.push(&self[at..to]); to = at; if at == 0 { break; } clack_std_pure_char_before(self, at, &mut n); at -= n; }
            out.push(&self[..to]); return out;
        }
        while out.len() + 1 < most { let at = clack_std_pure_rfind(self, &what, set, to, &mut n); if at < 0 { break; } out.push(&self[at as usize + n..to]); to = at as usize; }
        out.push(&self[..to]); out
    }
    pub fn rsplit<P: Pat__>(&self, p: P) -> Vec<&str> { self.rsplitn(self.len() + 2, p) }
    pub fn split_terminator<P: Pat__>(&self, p: P) -> Vec<&str> { let mut all = self.splitn(self.len() + 2, p); if all[all.len() - 1].len() == 0 { all.pop(); } all }
    pub fn split_inclusive<P: Pat__>(&self, p: P) -> Vec<&str> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<&str> = Vec::new(); let mut from = 0; let mut n = 0;
        if what.len() == 0 && !set {
            out.push(&self[0..0]);
            let mut at = 0;
            while at < self.len() { clack_std_pure_char_at(self, at, &mut n); out.push(&self[at..at + n]); at += n; }
            return out;
        }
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
        if what.len() == 0 && !set {
            let mut at = 0;
            loop { out.push((at, &self[at..at])); if at == self.len() { break; } clack_std_pure_char_at(self, at, &mut n); at += n; }
            return out;
        }
        loop { let at = clack_std_pure_find(self, &what, set, from, &mut n); if at < 0 { break; } out.push((at as usize, &self[at as usize..at as usize + n])); from = at as usize + n; }
        out
    }
    pub fn get__(&self, from: usize, end: usize, over: usize) -> Option<&str> { let to = if over > 1 { self.len() } else { end + over }; if from > to || !self.is_char_boundary(from) || !self.is_char_boundary(to) { None } else { Some(&self[from..to]) } }
    pub fn drain__(&mut self, from: usize, end: usize, over: usize) -> Vec<char> { let to = if over > 1 { self.len() } else { end + over }; let mut out: Vec<char> = Vec::new(); for c in self[from..to].chars() { out.push(c); } let s = format!("{}{}", &self[..from], &self[to..]); *self = s; out }
    pub fn capacity(&self) -> usize { clack_std_pure_room(self) }
    pub fn leak(self) -> &'static str { clack_std_pure_kept(&self) }
    pub fn replace_range__(&mut self, from: usize, end: usize, over: usize, with: &str) { let to = if over > 1 { self.len() } else { end + over }; let s = format!("{}{}{}", &self[..from], with, &self[to..]); *self = s; }
    pub fn repeat(&self, n: usize) -> String { let mut s = String::new(); for _ in 0..n { s.push_str(self); } s }
    pub fn replacen<P: Pat__>(&self, p: P, with: &str, most: usize) -> String { let cap = if most > self.len() + 1 { self.len() + 1 } else { most }; let parts = self.splitn(cap + 1, p); parts.join(with) }
    pub fn replace_once<P: Pat__>(&self, p: P, with: &str) -> String { self.replacen(p, with, 1) }
    pub fn truncate(&mut self, n: usize) { if n < self.len() { let s = self[..n].to_string(); *self = s; } }
    pub fn pop(&mut self) -> Option<char> { if self.len() == 0 { return None; } let mut n = 0; let c = clack_std_pure_char_before(self, self.len(), &mut n); let to = self.len() - n; self.truncate(to); Some(c) }
    pub fn remove(&mut self, at: usize) -> char { let mut n = 0; let c = clack_std_pure_char_at(self, at, &mut n); let s = format!("{}{}", &self[..at], &self[at + n..]); *self = s; c }
    pub fn insert(&mut self, at: usize, c: char) { let s = format!("{}{}{}", &self[..at], c, &self[at..]); *self = s; }
    pub fn insert_str(&mut self, at: usize, t: &str) { let s = format!("{}{}{}", &self[..at], t, &self[at..]); *self = s; }
    pub fn split_off(&mut self, at: usize) -> String { let rest = self[at..].to_string(); self.truncate(at); rest }
    pub fn as_deref(&self) -> &str { self }
    pub fn retain<F: FnMut(char) -> bool>(&mut self, f: F) { let mut f = f; let mut s = String::with_capacity(self.len()); let mut at = 0; let mut n = 0; while at < self.len() { let c = clack_std_pure_char_at(self, at, &mut n); if f(c) { s.push(c); } at += n; } *self = s; }
    pub fn reserve(&mut self, n: usize) { }
    pub fn reserve_exact(&mut self, n: usize) { }
    pub fn shrink_to_fit(&mut self) { }
    pub fn shrink_to(&mut self, n: usize) { }
    pub fn encode_utf16(&self) -> Vec<u16> { let mut out: Vec<u16> = Vec::new(); for (at, c) in self.char_indices() { let n = c as u32; if n < 65536 { out.push(n as u16); } else { out.push((55296 + ((n - 65536) >> 10)) as u16); out.push((56320 + ((n - 65536) & 1023)) as u16); } } out }
    pub fn rsplit_terminator<P: Pat__>(&self, p: P) -> Vec<&str> { let mut all = self.rsplit(p); if all[0].len() == 0 { all.remove(0); } all }
    pub fn split_at_checked(&self, at: usize) -> Option<(&str, &str)> { if self.is_char_boundary(at) { Some((&self[..at], &self[at..])) } else { None } }
    pub fn trim_ascii_start(&self) -> &str { let mut at = 0; for b in self.as_bytes() { if !b.is_ascii_whitespace() { break; } at += 1; } &self[at..] }
    pub fn trim_ascii_end(&self) -> &str { let mut to = self.len(); while to > 0 && self.as_bytes()[to - 1].is_ascii_whitespace() { to -= 1; } &self[..to] }
    pub fn trim_ascii(&self) -> &str { let mut at = 0; for b in self.as_bytes() { if !b.is_ascii_whitespace() { break; } at += 1; } let mut to = self.len(); while to > at && self.as_bytes()[to - 1].is_ascii_whitespace() { to -= 1; } &self[at..to] }
    pub fn rmatches<P: Pat__>(&self, p: P) -> Vec<&str> { let mut out: Vec<&str> = Vec::new(); for (at, s) in self.rmatch_indices(p) { out.push(s); } out }
    pub fn rmatch_indices<P: Pat__>(&self, p: P) -> Vec<(usize, &str)> {
        let what = p.pat__(); let set = p.set__(); let mut out: Vec<(usize, &str)> = Vec::new(); let mut to = self.len(); let mut n = 0;
        if what.len() == 0 && !set {
            loop { out.push((to, &self[to..to])); if to == 0 { break; } clack_std_pure_char_before(self, to, &mut n); to -= n; }
            return out;
        }
        loop { let at = clack_std_pure_rfind(self, &what, set, to, &mut n); if at < 0 { break; } out.push((at as usize, &self[at as usize..at as usize + n])); to = at as usize; }
        out
    }
    pub fn floor_char_boundary(&self, at: usize) -> usize { if at >= self.len() { return self.len(); } let mut i = at; while !self.is_char_boundary(i) { i -= 1; } i }
    pub fn ceil_char_boundary(&self, at: usize) -> usize { if at >= self.len() { return self.len(); } let mut i = at; while !self.is_char_boundary(i) { i += 1; } i }
    pub fn escape_debug(&self) -> String { clack_str_escape_debug(self) }
    pub fn escape_default(&self) -> String { let mut s = String::new(); for (at, c) in self.char_indices() { s.push_str(&c.escape_default()); } s }
    pub fn escape_unicode(&self) -> String { let mut s = String::new(); for (at, c) in self.char_indices() { s.push_str(&c.escape_unicode()); } s }
    // `s.replace(p, with)` of something else than a text or a character
    pub fn replace_any__<P: Pat__>(&self, p: P, with: &str) -> String { self.replacen(p, with, self.len() + 1) }
    pub fn replace_by__<F: FnMut(char) -> bool>(&self, f: F, with: &str) -> String { self.replacen_by__(f, with, self.len()) }
    pub fn replacen_by__<F: FnMut(char) -> bool>(&self, f: F, with: &str, most: usize) -> String {
        let mut f = f; let mut s = String::new(); let mut at = 0; let mut n = 0; let mut left = most;
        while at < self.len() { let c = clack_std_pure_char_at(self, at, &mut n); if left > 0 && f(c) { s.push_str(with); left -= 1; } else { s.push(c); } at += n; }
        s
    }
}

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
    pub fn encode_utf8(self, b: &mut [u8]) -> String { let s = self.to_string(); let mut i = 0; for x in s.as_bytes() { b[i] = x; i += 1; } s }
    pub fn len_utf8(self) -> usize { let n = self as u32; if n < 0x80 { 1 } else if n < 0x800 { 2 } else if n < 0x10000 { 3 } else { 4 } }
    pub fn len_utf16(self) -> usize { if (self as u32) < 0x10000 { 1 } else { 2 } }
    pub fn from_u32(n: u32) -> Option<char> { if n > 0x10FFFF || (n >= 0xD800 && n < 0xE000) { None } else { Some(clack_std_pure_char_of(n)) } }
    pub fn escape_unicode(self) -> String { format!("\\u{{{:x}}}", self as u32) }
    pub fn escape_default(self) -> String { match self { '\t' => "\\t".to_string(), '\r' => "\\r".to_string(), '\n' => "\\n".to_string(), '\'' => "\\'".to_string(), '"' => "\\\"".to_string(), '\\' => "\\\\".to_string(), c => if c as u32 >= 32 && (c as u32) < 127 { c.to_string() } else { c.escape_unicode() } } }
    pub fn escape_debug(self) -> String { if self == '"' { return "\\\"".to_string(); } let s = format!("{:?}", self); s[1..s.len() - 1].to_string() }
    pub fn from_digit(n: u32, base: u32) -> Option<char> { if n >= base { None } else if n < 10 { Some(clack_std_pure_char_of(48 + n)) } else { Some(clack_std_pure_char_of(87 + n)) } }
}

impl<N: Int__> N {
    pub fn from_str_radix(s: &str, base: u32) -> Result<N, ParseIntError> {
        if base < 2 || base > 36 { panic!("from_str_radix: radix must lie in the range [2, 36]"); }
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
    pub fn checked_pow(self, n: u32) -> Option<N> {
        let mut r: N = 1; let mut by = self; let mut left = n;
        while left > 0 {
            if left % 2 == 1 { match r.checked_mul(by) { Some(x) => { r = x; } None => { return None; } } }
            left = left / 2; if left > 0 { match by.checked_mul(by) { Some(x) => { by = x; } None => { return None; } } }
        }
        Some(r)
    }
    pub fn saturating_add(self, x: N) -> N { match self.checked_add(x) { Some(r) => r, None => if x < 0 { N::MIN } else { N::MAX } } }
    pub fn saturating_sub(self, x: N) -> N { match self.checked_sub(x) { Some(r) => r, None => if x < 0 { N::MAX } else { N::MIN } } }
    pub fn saturating_mul(self, x: N) -> N { match self.checked_mul(x) { Some(r) => r, None => if (self < 0) != (x < 0) { N::MIN } else { N::MAX } } }
    pub fn saturating_pow(self, n: u32) -> N { match self.checked_pow(n) { Some(r) => r, None => if self < 0 && n % 2 == 1 { N::MIN } else { N::MAX } } }
    pub fn overflowing_add(self, x: N) -> (N, bool) { (self.wrapping_add(x), self.checked_add(x).is_none()) }
    pub fn overflowing_sub(self, x: N) -> (N, bool) { (self.wrapping_sub(x), self.checked_sub(x).is_none()) }
    pub fn overflowing_mul(self, x: N) -> (N, bool) { (self.wrapping_mul(x), self.checked_mul(x).is_none()) }
    pub fn overflowing_neg(self) -> (N, bool) { let zero: N = 0; zero.overflowing_sub(self) }
    pub fn overflowing_abs(self) -> (N, bool) { if self < 0 { self.overflowing_neg() } else { (self, false) } }
    pub fn overflowing_shl(self, n: u32) -> (N, bool) { (self.wrapping_shl(n), n >= self.bits__()) }
    pub fn overflowing_shr(self, n: u32) -> (N, bool) { (self.wrapping_shr(n), n >= self.bits__()) }
    pub fn overflowing_pow(self, n: u32) -> (N, bool) { (self.wrapping_pow(n), self.checked_pow(n).is_none()) }
    pub fn wrapping_abs(self) -> N { if self < 0 { let zero: N = 0; zero.wrapping_sub(self) } else { self } }
    pub fn wrapping_pow(self, n: u32) -> N { let mut r: N = 1; let mut by = self; let mut left = n; while left > 0 { if left % 2 == 1 { r = r.wrapping_mul(by); } by = by.wrapping_mul(by); left = left / 2; } r }
    pub fn checked_shl(self, n: u32) -> Option<N> { if n >= self.bits__() { None } else { Some(self << n) } }
    pub fn checked_shr(self, n: u32) -> Option<N> { if n >= self.bits__() { None } else { Some(self >> n) } }
    pub fn checked_rem_euclid(self, x: N) -> Option<N> { match self.checked_rem(x) { Some(_) => Some(self.rem_euclid(x)), None => None } }
    pub fn checked_div_euclid(self, x: N) -> Option<N> { match self.checked_div(x) { Some(_) => Some(self.div_euclid(x)), None => None } }
    pub fn checked_add_signed(self, x: <N as Signed__>::Of) -> Option<N> { let by = x as N; if x < 0 { let zero: N = 0; self.checked_sub(zero.wrapping_sub(by)) } else { self.checked_add(by) } }
    pub fn saturating_add_signed(self, x: <N as Signed__>::Of) -> N { match self.checked_add_signed(x) { Some(r) => r, None => if x < 0 { N::MIN } else { N::MAX } } }
    pub fn wrapping_add_signed(self, x: <N as Signed__>::Of) -> N { self.wrapping_add(x as N) }
    pub fn overflowing_add_signed(self, x: <N as Signed__>::Of) -> (N, bool) { (self.wrapping_add(x as N), self.checked_add_signed(x).is_none()) }
    pub fn checked_add_unsigned(self, x: <N as Unsigned__>::Of) -> Option<N> { let r = self.wrapping_add(x as N); if r < self { None } else { Some(r) } }
    pub fn checked_sub_unsigned(self, x: <N as Unsigned__>::Of) -> Option<N> { let r = self.wrapping_sub(x as N); if r > self { None } else { Some(r) } }
    pub fn saturating_add_unsigned(self, x: <N as Unsigned__>::Of) -> N { match self.checked_add_unsigned(x) { Some(r) => r, None => N::MAX } }
    pub fn saturating_sub_unsigned(self, x: <N as Unsigned__>::Of) -> N { match self.checked_sub_unsigned(x) { Some(r) => r, None => N::MIN } }
    pub fn wrapping_add_unsigned(self, x: <N as Unsigned__>::Of) -> N { self.wrapping_add(x as N) }
    pub fn wrapping_sub_unsigned(self, x: <N as Unsigned__>::Of) -> N { self.wrapping_sub(x as N) }
    pub fn abs_diff(self, x: N) -> <N as Unsigned__>::Of { if self < x { x.wrapping_sub(self) as <N as Unsigned__>::Of } else { self.wrapping_sub(x) as <N as Unsigned__>::Of } }
    pub fn unsigned_abs(self) -> <N as Unsigned__>::Of { if self < 0 { let zero: N = 0; zero.wrapping_sub(self) as <N as Unsigned__>::Of } else { self as <N as Unsigned__>::Of } }
    pub fn rem_euclid(self, x: N) -> N { let r = self % x; if r < 0 { if x < 0 { r.wrapping_sub(x) } else { r + x } } else { r } }
    pub fn div_euclid(self, x: N) -> N { let q = self / x; if self % x < 0 { if x > 0 { q - 1 } else { q + 1 } } else { q } }
    pub fn div_ceil(self, x: N) -> N { let q = self / x; let r = self % x; if (r > 0 && x > 0) || (r < 0 && x < 0) { q + 1 } else { q } }
    pub fn next_multiple_of(self, x: N) -> N { let r = self % x; if r == 0 { self } else if (r > 0) == (x > 0) { self + (x - r) } else { self - r } }
    pub fn bits__(self) -> u32 { (size_of__::<N>() * 8) as u32 }
    pub fn count_ones(self) -> u32 { let all = self.bits__(); if all > 64 { clack_bits_ones(self as u64) + clack_bits_ones((self >> (all - 64)) as u64) } else { clack_bits_ones((self as u64) << (64 - all)) } }
    pub fn count_zeros(self) -> u32 { self.bits__() - self.count_ones() }
    pub fn leading_zeros(self) -> u32 { let all = self.bits__(); if all > 64 { let n = clack_bits_above((self >> (all - 64)) as u64); if n < 64 { n } else { 64 + clack_bits_above(self as u64) } } else { let n = clack_bits_above((self as u64) << (64 - all)); if n < all { n } else { all } } }
    pub fn trailing_zeros(self) -> u32 { let all = self.bits__(); let n = clack_bits_below(self as u64); if n < 64 { if n < all { n } else { all } } else if all > 64 { 64 + clack_bits_below((self >> (all - 64)) as u64) } else { all } }
    pub fn leading_ones(self) -> u32 { (!self).leading_zeros() }
    pub fn trailing_ones(self) -> u32 { (!self).trailing_zeros() }
    pub fn reverse_bits(self) -> N { let all = self.bits__(); let mut r: N = 0; let mut i = 0; while i < all { if (self >> i) & 1 == 1 { let one: N = 1; r = r | (one << (all - 1 - i)); } i += 1; } r }
    pub fn is_power_of_two(self) -> bool { self > 0 && self & (self - 1) == 0 }
    pub fn next_power_of_two(self) -> N { let mut p: N = 1; while p < self { p = p * 2; } p }
    pub fn checked_next_power_of_two(self) -> Option<N> { let mut p: N = 1; while p < self { match p.checked_mul(2) { Some(x) => { p = x; } None => { return None; } } } Some(p) }
    pub fn checked_next_multiple_of(self, x: N) -> Option<N> { match self.checked_rem(x) { Some(r) => if r == 0 { Some(self) } else if (r > 0) == (x > 0) { self.checked_add(x - r) } else { self.checked_sub(r) }, None => None } }
    pub fn is_multiple_of(self, x: N) -> bool { if x == 0 { self == 0 } else { self % x == 0 } }
    pub fn signum(self) -> N { if self > 0 { 1 } else if self == 0 { 0 } else { let zero: N = 0; zero.wrapping_sub(1) } }
    pub fn is_negative(self) -> bool { self < 0 }
    pub fn is_positive(self) -> bool { self > 0 }
    pub fn wrapping_shl(self, n: u32) -> N { self << (n % self.bits__()) }
    pub fn wrapping_shr(self, n: u32) -> N { self >> (n % self.bits__()) }
    pub fn rotate_left(self, n: u32) -> N { let all = self.bits__(); let by = n % all; let none: N = 0; if by == 0 { self } else if N::MIN == none { (self << by) | (self >> (all - by)) } else { (self << by) | ((self >> (all - by)) & !(!none << by)) } }
    pub fn rotate_right(self, n: u32) -> N { let all = self.bits__(); let by = n % all; let none: N = 0; if by == 0 { self } else if N::MIN == none { (self >> by) | (self << (all - by)) } else { ((self >> by) & !(!none << (all - by))) | (self << (all - by)) } }
    pub fn swap_bytes(self) -> N { let all = self.bits__(); if all == 8 { return self; } let mut r: N = 0; let mut i = 0; while i < all { r = (r << 8) | (((self >> i) as u8) as N); i += 8; } r }
    pub fn to_be(self) -> N { self.swap_bytes() }
    pub fn to_le(self) -> N { self }
    pub fn to_le_bytes(self) -> Vec<u8> { let mut out: Vec<u8> = Vec::new(); let mut i = 0; while i < self.bits__() { out.push((self >> i) as u8); i += 8; } out }
    pub fn to_ne_bytes(self) -> Vec<u8> { self.to_le_bytes() }
    pub fn to_be_bytes(self) -> Vec<u8> { let mut out = self.to_le_bytes(); out.reverse(); out }
    pub fn from_le_bytes(b: Vec<u8>) -> N { let mut r: N = 0; let mut i = 0; while i < b.len() { r = r | ((b[i] as N) << (8 * i as u32)); i += 1; } r }
    pub fn from_ne_bytes(b: Vec<u8>) -> N { N::from_le_bytes(b) }
    pub fn from_be_bytes(b: Vec<u8>) -> N { let mut r: N = 0; let mut i = 0; while i < b.len() { r = r | ((b[b.len() - 1 - i] as N) << (8 * i as u32)); i += 1; } r }
    pub fn isqrt(self) -> N { if self < 0 { panic!("argument of integer square root cannot be negative"); } let mut x = clack_std_pure_math(self as f64, 0.0, 0) as N; while x > 0 && x > self / x { x = x - 1; } while x < N::MAX && x + 1 <= self / (x + 1) { x = x + 1; } x }
    pub fn checked_isqrt(self) -> Option<N> { if self < 0 { None } else { Some(self.isqrt()) } }
    pub fn checked_ilog2(self) -> Option<u32> { if self > 0 { Some(self.bits__() - 1 - self.leading_zeros()) } else { None } }
    pub fn checked_ilog(self, base: N) -> Option<u32> { if self <= 0 || base < 2 { return None; } let mut n = 0; let mut x = self; while x >= base { x = x / base; n += 1; } Some(n) }
    pub fn checked_ilog10(self) -> Option<u32> { self.checked_ilog(10) }
    pub fn ilog2(self) -> u32 { self.checked_ilog2().expect("argument of integer logarithm must be positive") }
    pub fn ilog10(self) -> u32 { self.checked_ilog(10).expect("argument of integer logarithm must be positive") }
    pub fn ilog(self, base: N) -> u32 { self.checked_ilog(base).expect("argument of integer logarithm must be positive") }
}
trait Signed__ { type Of; }
impl Signed__ for i8 { type Of = i8; }
impl Signed__ for i16 { type Of = i16; }
impl Signed__ for i32 { type Of = i32; }
impl Signed__ for i64 { type Of = i64; }
impl Signed__ for i128 { type Of = i128; }
impl Signed__ for isize { type Of = isize; }
impl Signed__ for u8 { type Of = i8; }
impl Signed__ for u16 { type Of = i16; }
impl Signed__ for u32 { type Of = i32; }
impl Signed__ for u64 { type Of = i64; }
impl Signed__ for u128 { type Of = i128; }
impl Signed__ for usize { type Of = isize; }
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
    fn kind__(self) -> i64 { let odd: f64 = 16777217.0; if (odd as N) as f64 == odd { 0 } else { 32 } }  /* that number has no place in an f32, which has functions of its own that may differ in the last bit */
    pub fn fract(self) -> N { self - self.trunc() }
    pub fn signum(self) -> N { if self.is_nan() { self } else if self.is_sign_negative() { 0.0 - 1.0 } else { 1.0 } }
    pub fn copysign(self, x: N) -> N { if self.is_sign_negative() == x.is_sign_negative() { self } else { -self } }
    pub fn is_sign_negative(self) -> bool { clack_std_pure_bits(self as f64) >> 63 == 1 }
    pub fn is_sign_positive(self) -> bool { !self.is_sign_negative() }
    pub fn is_infinite(self) -> bool { !self.is_nan() && !self.is_finite() }
    pub fn recip(self) -> N { 1.0 / self }
    pub fn to_radians(self) -> N { self * (3.14159265358979323846264338327950288 / 180.0) }
    pub fn to_degrees(self) -> N { self * 57.2957795130823208767981548141051703 }
    pub fn log10(self) -> N { clack_std_pure_math(self as f64, 0.0, 1 + self.kind__()) as N }
    pub fn log2(self) -> N { clack_std_pure_math(self as f64, 0.0, 2 + self.kind__()) as N }
    pub fn log(self, base: N) -> N { self.ln() / base.ln() }
    pub fn ln_1p(self) -> N { clack_std_pure_math(self as f64, 0.0, 3 + self.kind__()) as N }
    pub fn exp_m1(self) -> N { clack_std_pure_math(self as f64, 0.0, 4 + self.kind__()) as N }
    pub fn exp2(self) -> N { clack_std_pure_math(self as f64, 0.0, 5 + self.kind__()) as N }
    pub fn cbrt(self) -> N { clack_std_pure_math(self as f64, 0.0, 6 + self.kind__()) as N }
    pub fn asin(self) -> N { clack_std_pure_math(self as f64, 0.0, 7 + self.kind__()) as N }
    pub fn acos(self) -> N { clack_std_pure_math(self as f64, 0.0, 8 + self.kind__()) as N }
    pub fn atan(self) -> N { clack_std_pure_math(self as f64, 0.0, 9 + self.kind__()) as N }
    pub fn sinh(self) -> N { clack_std_pure_math(self as f64, 0.0, 10 + self.kind__()) as N }
    pub fn cosh(self) -> N { clack_std_pure_math(self as f64, 0.0, 11 + self.kind__()) as N }
    pub fn tanh(self) -> N { clack_std_pure_math(self as f64, 0.0, 12 + self.kind__()) as N }
    pub fn atan2(self, x: N) -> N { clack_std_pure_math(self as f64, x as f64, 13 + self.kind__()) as N }
    pub fn hypot(self, x: N) -> N { clack_std_pure_math(self as f64, x as f64, 14 + self.kind__()) as N }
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

impl<T: Ord> Vec<T> {
    // What stands at `at` when all is in order; the order of the rest is not told, and all of it is in order here. It gives nothing.
    pub fn select_nth_unstable(&mut self, at: usize) { if at >= self.len() { panic!("partition_at_index index {} greater than length of slice {}", at, self.len()); } self.sort(); }
}
impl<T> Vec<T> {
    pub fn as_slice(&self) -> &Vec<T> { self }
    pub fn as_mut_slice(&mut self) -> &mut Vec<T> { self }
    pub fn into_boxed_slice(self) -> Vec<T> { self }
    pub fn into_vec(self) -> Vec<T> { self }
    pub fn split_off(&mut self, at: usize) -> Vec<T> { if at > self.len() { panic!("`at` split index (is {}) should be <= len (is {})", at, self.len()); } let mut out: Vec<T> = Vec::with_capacity(self.len() - at); while self.len() > at { match self.pop() { Some(x) => { out.push(x); } None => {} } } out.reverse(); out }
    pub fn drain__(&mut self, from: usize, end: usize, over: usize) -> Vec<T> { let to = if over > 1 { self.len() } else { end + over }; if to > self.len() || from > to { panic!("range {}..{} out of range for slice of length {}", from, to, self.len()); } let mut rest = self.split_off(to); let out = self.split_off(from); self.append(&mut rest); out }
    pub fn splice__(&mut self, from: usize, end: usize, over: usize, with: Vec<T>) -> Vec<T> { let to = if over > 1 { self.len() } else { end + over }; let mut rest = self.split_off(to); let out = self.split_off(from); let mut with = with; self.append(&mut with); self.append(&mut rest); out }
    pub fn split_first(&self) -> Option<(&T, &[T])> { if self.len() == 0 { None } else { Some((&self[0], &self[1..])) } }
    pub fn split_last(&self) -> Option<(&T, &[T])> { let n = self.len(); if n == 0 { None } else { Some((&self[n - 1], &self[..n - 1])) } }
    pub fn split_at(&self, at: usize) -> (&[T], &[T]) { (&self[..at], &self[at..]) }
    pub fn get__(&self, from: usize, end: usize, over: usize) -> Option<&[T]> { let to = if over > 1 { self.len() } else { end + over }; if from > to || to > self.len() { None } else { Some(&self[from..to]) } }
    pub fn from_end__(&mut self) -> Vec<&mut T> { let all: &[T] = self; let mut i = all.len(); let mut out: Vec<&mut T> = Vec::with_capacity(i); while i > 0 { i -= 1; out.push(to_change__(&all[i])); } out }
    pub fn split_at_mut(&mut self, at: usize) -> (&mut [T], &mut [T]) { let all: &[T] = self; (to_change__(&all[..at]), to_change__(&all[at..])) }
    pub fn split_first_mut(&mut self) -> Option<(&mut T, &mut [T])> { if self.len() == 0 { return None; } let all: &[T] = self; Some((to_change__(&all[0]), to_change__(&all[1..]))) }
    pub fn split_last_mut(&mut self) -> Option<(&mut T, &mut [T])> { let n = self.len(); if n == 0 { return None; } let all: &[T] = self; Some((to_change__(&all[n - 1]), to_change__(&all[..n - 1]))) }
    pub fn get_mut__(&mut self, from: usize, end: usize, over: usize) -> Option<&mut [T]> { let to = if over > 1 { self.len() } else { end + over }; if from > to || to > self.len() { None } else { Some(&mut self[from..to]) } }
    pub fn chunks_mut(&mut self, n: usize) -> Vec<&mut [T]> { if n == 0 { panic!("chunk size must be non-zero"); } let all: &[T] = self; let mut out: Vec<&mut [T]> = Vec::new(); let mut i = 0; while i < all.len() { let to = if all.len() - i > n { i + n } else { all.len() }; out.push(to_change__(&all[i..to])); i = to; } out }
    pub fn chunks_exact_mut(&mut self, n: usize) -> Vec<&mut [T]> { if n == 0 { panic!("chunk size must be non-zero"); } let all: &[T] = self; let mut out: Vec<&mut [T]> = Vec::new(); let mut i = 0; while all.len() - i >= n { out.push(to_change__(&all[i..i + n])); i += n; } out }
    pub fn rchunks_mut(&mut self, n: usize) -> Vec<&mut [T]> { if n == 0 { panic!("chunk size must be non-zero"); } let all: &[T] = self; let mut out: Vec<&mut [T]> = Vec::new(); let mut to = all.len(); while to > 0 { let from = if to > n { to - n } else { 0 }; out.push(to_change__(&all[from..to])); to = from; } out }
    pub fn split_mut<F: FnMut(&T) -> bool>(&mut self, f: F) -> Vec<&mut [T]> { let mut f = f; let all: &[T] = self; let mut out: Vec<&mut [T]> = Vec::new(); let mut from = 0; for i in 0..all.len() { if f(&all[i]) { out.push(to_change__(&all[from..i])); from = i + 1; } } out.push(to_change__(&all[from..])); out }
    pub fn windows(&self, n: usize) -> Vec<&[T]> { if n == 0 { panic!("window size must be non-zero"); } let mut out: Vec<&[T]> = Vec::new(); let mut i = 0; while self.len() >= n && i <= self.len() - n { out.push(&self[i..i + n]); i += 1; } out }
    pub fn chunks(&self, n: usize) -> Vec<&[T]> { if n == 0 { panic!("chunk size must be non-zero"); } let mut out: Vec<&[T]> = Vec::new(); let mut i = 0; while i < self.len() { let to = if self.len() - i > n { i + n } else { self.len() }; out.push(&self[i..to]); i = to; } out }
    pub fn chunks_exact(&self, n: usize) -> Vec<&[T]> { if n == 0 { panic!("chunk size must be non-zero"); } let mut out: Vec<&[T]> = Vec::new(); let mut i = 0; while self.len() - i >= n { out.push(&self[i..i + n]); i += n; } out }
    pub fn rchunks(&self, n: usize) -> Vec<&[T]> { if n == 0 { panic!("chunk size must be non-zero"); } let mut out: Vec<&[T]> = Vec::new(); let mut to = self.len(); while to > 0 { let from = if to > n { to - n } else { 0 }; out.push(&self[from..to]); to = from; } out }
    pub fn chunk_by<F: FnMut(&T, &T) -> bool>(&self, f: F) -> Vec<&[T]> { let mut f = f; let mut out: Vec<&[T]> = Vec::new(); let mut from = 0; for i in 1..self.len() + 1 { if i == self.len() || !f(&self[i - 1], &self[i]) { out.push(&self[from..i]); from = i; } } if self.is_empty() { out.clear(); } out }
    pub fn swap_with_slice(&mut self, other: &mut [T]) { if self.len() != other.len() { panic!("destination and source slices have different lengths"); } for i in 0..self.len() { swap__(&mut self[i], &mut other[i]); } }
    fn turn__(&mut self, from: usize, to: usize) { let mut a = from; let mut b = to; while a + 1 < b { b -= 1; self.swap(a, b); a += 1; } }
    pub fn rotate_left(&mut self, n: usize) { let all = self.len(); if n > all { panic!("assertion failed: mid <= self.len()"); } self.turn__(0, n); self.turn__(n, all); self.turn__(0, all); }
    pub fn rotate_right(&mut self, n: usize) { let all = self.len(); if n > all { panic!("assertion failed: k <= self.len()"); } self.rotate_left(all - n); }
}
impl<T> Vec<T> {
    pub fn dedup_by<F: FnMut(&mut T, &mut T) -> bool>(&mut self, f: F) { let mut f = f; let all = self.split_off(0); for one in all { let mut x = one; let n = self.len(); let same = if n == 0 { false } else { f(&mut x, &mut self[n - 1]) }; if !same { self.push(x); } } }
    pub fn retain_mut<F: FnMut(&mut T) -> bool>(&mut self, f: F) { let mut f = f; let all = self.split_off(0); for one in all { let mut x = one; if f(&mut x) { self.push(x); } } }
    pub fn extract_if__<F: FnMut(&mut T) -> bool>(&mut self, from: usize, end: usize, over: usize, f: F) -> Vec<T> { let mut f = f; let to = if over > 1 { self.len() } else { end + over }; if to > self.len() || from > to { panic!("range {}..{} out of range for slice of length {}", from, to, self.len()); } let mut rest = self.split_off(to); let some = self.split_off(from); let mut out: Vec<T> = Vec::new(); for one in some { let mut x = one; if f(&mut x) { out.push(x); } else { self.push(x); } } self.append(&mut rest); out }
    pub fn pop_if<F: FnOnce(&mut T) -> bool>(&mut self, f: F) -> Option<T> { let n = self.len(); if n == 0 { return None; } if f(&mut self[n - 1]) { self.pop() } else { None } }
    pub fn fill_with<F: FnMut() -> T>(&mut self, f: F) { let mut f = f; for i in 0..self.len() { self[i] = f(); } }
    pub fn resize_with<F: FnMut() -> T>(&mut self, n: usize, f: F) { let mut f = f; while self.len() > n { self.pop(); } while self.len() < n { self.push(f()); } }
    pub fn is_sorted_by<F: FnMut(&T, &T) -> bool>(&self, f: F) -> bool { let mut f = f; for i in 1..self.len() { if !f(&self[i - 1], &self[i]) { return false; } } true }
    pub fn is_sorted_by_key<K: PartialOrd, F: FnMut(&T) -> K>(&self, f: F) -> bool { if self.is_empty() { return true; } let mut f = f; let mut prev = f(&self[0]); for i in 1..self.len() { let cur = f(&self[i]); if !(prev <= cur) { return false; } prev = cur; } true }
    pub fn split_at_checked(&self, at: usize) -> Option<(&[T], &[T])> { if at <= self.len() { Some((&self[..at], &self[at..])) } else { None } }
    pub fn split_by__<F: FnMut(&T) -> bool>(&self, f: F) -> Vec<&[T]> { let mut f = f; let mut all: Vec<&[T]> = Vec::new(); let mut from = 0; for i in 0..self.len() { if f(&self[i]) { all.push(&self[from..i]); from = i + 1; } } all.push(&self[from..]); all }
    pub fn splitn_by__<F: FnMut(&T) -> bool>(&self, most: usize, f: F) -> Vec<&[T]> { let mut f = f; let mut all: Vec<&[T]> = Vec::new(); if most == 0 { return all; } let mut from = 0; for i in 0..self.len() { if all.len() + 1 < most && f(&self[i]) { all.push(&self[from..i]); from = i + 1; } } all.push(&self[from..]); all }
    pub fn rsplitn_by__<F: FnMut(&T) -> bool>(&self, most: usize, f: F) -> Vec<&[T]> { let mut f = f; let mut all: Vec<&[T]> = Vec::new(); if most == 0 { return all; } let mut to = self.len(); let mut i = to; while i > 0 { i -= 1; if all.len() + 1 < most && f(&self[i]) { all.push(&self[i + 1..to]); to = i; } } all.push(&self[..to]); all }
    pub fn rsplit_by__<F: FnMut(&T) -> bool>(&self, f: F) -> Vec<&[T]> { self.rsplitn_by__(self.len() + 1, f) }
    pub fn split_inclusive_by__<F: FnMut(&T) -> bool>(&self, f: F) -> Vec<&[T]> { let mut f = f; let mut all: Vec<&[T]> = Vec::new(); let mut from = 0; for i in 0..self.len() { if f(&self[i]) { all.push(&self[from..i + 1]); from = i + 1; } } if from < self.len() { all.push(&self[from..]); } all }
}
impl Vec<u8> {
    pub fn is_ascii(&self) -> bool { for b in self { if *b > 127 { return false; } } true }
    pub fn to_ascii_uppercase(&self) -> Vec<u8> { let mut v: Vec<u8> = Vec::with_capacity(self.len()); for b in self { v.push(b.to_ascii_uppercase()); } v }
    pub fn to_ascii_lowercase(&self) -> Vec<u8> { let mut v: Vec<u8> = Vec::with_capacity(self.len()); for b in self { v.push(b.to_ascii_lowercase()); } v }
    pub fn make_ascii_uppercase(&mut self) { for i in 0..self.len() { self[i] = self[i].to_ascii_uppercase(); } }
    pub fn make_ascii_lowercase(&mut self) { for i in 0..self.len() { self[i] = self[i].to_ascii_lowercase(); } }
    pub fn eq_ignore_ascii_case(&self, other: &[u8]) -> bool { if self.len() != other.len() { return false; } for i in 0..self.len() { if self[i].to_ascii_lowercase() != other[i].to_ascii_lowercase() { return false; } } true }
    pub fn trim_ascii_start(&self) -> &[u8] { let mut at = 0; while at < self.len() && self[at].is_ascii_whitespace() { at += 1; } &self[at..] }
    pub fn trim_ascii_end(&self) -> &[u8] { let mut to = self.len(); while to > 0 && self[to - 1].is_ascii_whitespace() { to -= 1; } &self[..to] }
    pub fn trim_ascii(&self) -> &[u8] { let mut at = 0; while at < self.len() && self[at].is_ascii_whitespace() { at += 1; } let mut to = self.len(); while to > at && self[to - 1].is_ascii_whitespace() { to -= 1; } &self[at..to] }
    pub fn escape_ascii(&self) -> String { let mut s = String::new(); for b in self { let n = *b; if n == 9 || n == 10 || n == 13 || n == 34 || n == 39 || n == 92 || (n > 31 && n < 127) { s.push_str(&(n as char).escape_default()); } else { s.push_str(&format!("\\x{:02x}", n)); } } s }
}
impl<T: Clone> Vec<T> {
    pub fn extend_from_within__(&mut self, from: usize, end: usize, over: usize) { let to = if over > 1 { self.len() } else { end + over }; for i in from..to { let x = self[i].clone(); self.push(x); } }
    pub fn copy_within__(&mut self, from: usize, end: usize, over: usize, at: usize) { let to = if over > 1 { self.len() } else { end + over }; let part = self[from..to].to_vec(); let mut i = at; for x in part { self[i] = x; i += 1; } }
    pub fn join_one__(&self, with: &<T as Of__>::One) -> Vec<<T as Of__>::One> where T: Of__ { let mut out: Vec<<T as Of__>::One> = Vec::new(); for i in 0..self.len() { if i > 0 { out.push(with.clone()); } self[i].put__(&mut out); } out }
    pub fn join_list__(&self, with: &[<T as Of__>::One]) -> Vec<<T as Of__>::One> where T: Of__ { let mut out: Vec<<T as Of__>::One> = Vec::new(); for i in 0..self.len() { if i > 0 { out.extend_from_slice(with); } self[i].put__(&mut out); } out }
    pub fn to_vec(&self) -> Vec<T> { self[..] }
    pub fn to_owned(&self) -> Vec<T> { self[..] }
    pub fn into_owned(self) -> Vec<T> { self }
    pub fn extend_from_slice(&mut self, more: &[T]) { for x in more { self.push(x.clone()); } }
    pub fn fill(&mut self, x: T) { let n = self.len(); for i in 0..n { self[i] = x.clone(); } }
    pub fn copy_from_slice(&mut self, from: &[T]) { if from.len() != self.len() { panic!("copy_from_slice: source slice length ({}) does not match destination slice length ({})", from.len(), self.len()); } for i in 0..from.len() { self[i] = from[i].clone(); } }
    pub fn swap_with_slice(&mut self, with: &mut [T]) { if with.len() != self.len() { panic!("destination and source slices have different lengths"); } for i in 0..with.len() { swap__(&mut self[i], &mut with[i]); } }
    pub fn clone_from_slice(&mut self, from: &[T]) { self.copy_from_slice(from); }
    pub fn repeat(&self, n: usize) -> Vec<T> { let mut out = Vec::with_capacity(self.len() * n); for _ in 0..n { out.extend_from_slice(self); } out }
}
impl<T: PartialEq> Vec<T> {
    pub fn dedup(&mut self) { let mut i = 1; while i < self.len() { if self[i] == self[i - 1] { self.remove(i); } else { i += 1; } } }
    pub fn starts_with(&self, with: &[T]) -> bool { if with.len() > self.len() { return false; } for i in 0..with.len() { if self[i] != with[i] { return false; } } true }
    pub fn strip_prefix(&self, with: &[T]) -> Option<&[T]> { if self.starts_with(with) { Some(&self[with.len()..]) } else { None } }
    pub fn strip_suffix(&self, with: &[T]) -> Option<&[T]> { if self.ends_with(with) { Some(&self[..self.len() - with.len()]) } else { None } }
    pub fn ends_with(&self, with: &[T]) -> bool { if with.len() > self.len() { return false; } let at = self.len() - with.len(); for i in 0..with.len() { if self[at + i] != with[i] { return false; } } true }
}
impl<T: Ord> Vec<T> {
    pub fn binary_search(&self, x: &T) -> Result<usize, usize> { let mut size = self.len(); if size == 0 { return Err(0); } let mut base = 0usize; while size > 1 { let half = size / 2; if !Ord::cmp(&self[base + half], x).is_gt() { base += half; } size -= half; } let last = Ord::cmp(&self[base], x); if last.is_eq() { Ok(base) } else if last.is_lt() { Err(base + 1) } else { Err(base) } }
}
impl<T: PartialOrd> Vec<T> {
    pub fn is_sorted(&self) -> bool { for i in 1..self.len() { match PartialOrd::partial_cmp(&self[i - 1], &self[i]) { Some(Ordering::Greater) => { return false; } None => { return false; } _ => {} } } true }
}
impl<T: Join__> Vec<T> { pub fn concat(&self) -> <T as Join__>::Out { Join__::all__(self) } }
trait Of__ { type One: Clone; fn put__(&self, out: &mut Vec<Self::One>); }
impl<T: Clone> Of__ for Vec<T> { type One = T; fn put__(&self, out: &mut Vec<T>) { out.extend_from_slice(self); } }
impl<T: Of__> Of__ for &T { type One = <T as Of__>::One; fn put__(&self, out: &mut Vec<<T as Of__>::One>) { (**self).put__(out); } }
trait Join__ { type Out; fn all__(v: &Vec<Self>) -> Self::Out; }
impl Join__ for String { type Out = String; fn all__(v: &Vec<String>) -> String { let mut s = String::new(); for x in v { s.push_str(x); } s } }
impl Join__ for &String { type Out = String; fn all__(v: &Vec<&String>) -> String { let mut s = String::new(); for x in v { s.push_str(x); } s } }
impl<T: Clone> Join__ for Vec<T> { type Out = Vec<T>; fn all__(v: &Vec<Vec<T>>) -> Vec<T> { let mut s: Vec<T> = Vec::new(); for x in v { s.extend_from_slice(x); } s } }

impl<T> Option<T> {
    pub fn or(self, x: Option<T>) -> Option<T> { match self { Some(y) => Some(y), None => x } }
    pub fn and<U>(self, x: Option<U>) -> Option<U> { match self { Some(_) => x, None => None } }
    pub fn xor(self, x: Option<T>) -> Option<T> { match self { Some(a) => match x { Some(_) => None, None => Some(a) }, None => x } }
    pub fn zip<U>(self, x: Option<U>) -> Option<(T, U)> { match self { Some(a) => match x { Some(b) => Some((a, b)), None => None }, None => None } }
    pub fn as_slice(&self) -> Vec<&T> { let mut v = Vec::new(); match self { Some(x) => { v.push(x); } None => {} } v }
}
impl<T, E> Option<Result<T, E>> { pub fn transpose(self) -> Result<Option<T>, E> { match self { Some(Ok(x)) => Ok(Some(x)), Some(Err(e)) => Err(e), None => Ok(None) } } }

impl<T, E> Result<T, E> {
    pub fn or<F>(self, x: Result<T, F>) -> Result<T, F> { match self { Ok(y) => Ok(y), Err(_) => x } }
    pub fn and<U>(self, x: Result<U, E>) -> Result<U, E> { match self { Ok(_) => x, Err(e) => Err(e) } }
}
impl<T: Debug, E> Result<T, E> { pub fn expect_err(self, s: &str) -> E { match self { Ok(x) => { panic!("{}: {:?}", s, x); } Err(e) => e } } }
impl<T, E> Result<Option<T>, E> { pub fn transpose(self) -> Option<Result<T, E>> { match self { Ok(Some(x)) => Some(Ok(x)), Ok(None) => None, Err(e) => Some(Err(e)) } } }
