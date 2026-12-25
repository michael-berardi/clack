#!/usr/bin/env bash
# A name that nothing has is refused by `clack check`, not only when the program is built. For the names of a package see test_libc.sh.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-names.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
refuse() {  # what, the code, a program
  echo "$3" > "$tmp/r.cl"
  if "$clack" check "$tmp/r.cl" > "$tmp/log" 2>&1 || ! grep -q "error\[$2\]" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; fi
}
refuse "a constant" CL3005 'fn main() { let x = NOPE; }'
refuse "a constant in a constant" CL3005 'const A: i64 = NOPE + 1; fn main() {}'
refuse "a constant of a module" CL3005 'mod m { pub const A: i64 = 1; } fn main() { let x = m::B; }'
refuse "a constant of a module in a pattern" CL3005 'mod m { pub const A: i64 = 1; } fn main() { match 1 { m::B => {}, _ => {} } }'
refuse "a module" CL3005 'fn main() { let x = nowhere::B; }'
refuse "a type of a module" CL3003 'mod m { pub struct A { n: i64 } } fn f(x: m::B) {} fn main() {}'
refuse "a case of an enum" CL3005 'enum E { A } fn main() { let x = E::B; }'
refuse "a case of an enum in a pattern" CL3005 'enum E { A } fn main() { match E::A { E::A => {}, E::B => {}, _ => {} } }'
refuse "a limit of a number" CL3005 'fn main() { let x = i32::MOST; }'
cat > "$tmp/a.cl" <<'CL'
mod m { pub const A: i64 = 1; pub enum E { X, Y } pub struct P { pub n: i64 } }
use m::E::X;
type F = m::E;
const TWO: i64 = m::A + 1;
fn main() {
    let e = F::Y;
    let p = m::P { n: i32::MAX as i64 };
    match m::A { m::A => println!("A"), _ => {} }
    match e { F::X => {}, F::Y => println!("Y {} {} {}", TWO, crate::m::A, p.n) }
}
CL
"$clack" build -o "$tmp/a" "$tmp/a.cl" > "$tmp/log" 2>&1 || { echo "FAIL names that are there"; cat "$tmp/log"; exit 1; }
[ "$("$tmp/a" | tr '\n' ' ')" = "A Y 2 1 2147483647 " ] || { echo "FAIL output"; "$tmp/a"; exit 1; }
echo "ok   names that are not there are refused, and those that are there are found"
