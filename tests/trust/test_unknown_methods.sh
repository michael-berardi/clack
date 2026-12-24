#!/usr/bin/env bash
# `clack check` names a method that nothing has, where it is called, with the nearest one there is. It once let these pass, and only a build told.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-unknown.XXXXXX"); trap 'rm -rf "$tmp"' EXIT; export CLACK_CACHE_DIR="$tmp/cache"; count=0
told() {  # program, `type` and `method`, the nearest one or nothing
  printf '%s\n' "$1" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL accepted: $1"; exit 1; fi
  grep -qF "error[CL3009]: \`$2\` has no method \`$3\`" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not named: $1"; exit 1; }
  grep -qF "p.cl:1:" "$tmp/log" || { cat "$tmp/log"; echo "FAIL no place: $1"; exit 1; }
  if [ -n "$4" ]; then grep -qF "Did you mean \`$4\`?" "$tmp/log" || { cat "$tmp/log"; echo "FAIL not $4: $1"; exit 1; }
  elif grep -q "Did you mean" "$tmp/log"; then cat "$tmp/log"; echo "FAIL names another: $1"; exit 1; fi
  count=$((count + 1))
}
told 'fn main() { let v = vec![1, 2]; println!("{}", v.lenn()); }' 'Vec<i64>' lenn len
told 'fn unused(v: &[i64]) -> usize { v.length() } fn main() {}' 'Vec<i64>' length len
told 'fn main() { let mut v: Vec<String> = Vec::new(); v.append_one("a".to_string()); }' 'Vec<String>' append_one append
told 'fn main() { let a = [1, 2, 3]; println!("{}", a.summ()); }' 'Vec<i64>' summ sum
told 'struct P { a: i64 } impl P { fn area(&self) -> i64 { self.a } } fn main() { let p = P { a: 1 }; println!("{}", p.arae()); }' P arae area
told 'enum E { A } fn main() { let e = E::A; e.show(); }' E show ''
told 'fn main() { let n: i64 = 5; println!("{}", n.absolute()); }' i64 absolute abs
told 'fn main() { let x = 1.5; println!("{}", x.square_root()); }' f64 square_root ''
told 'fn main() { let c = '"'a'"'; println!("{}", c.is_digitt()); }' char is_digitt is_digit
told 'fn main() { let b = true; println!("{}", b.negate()); }' bool negate ''
told 'fn main() { let o: Option<i64> = Some(1); println!("{}", o.unwrp()); }' 'Option<i64>' unwrp unwrap
told 'fn main() { let r: Result<i64, String> = Ok(1); println!("{:?}", r.is_okay()); }' 'Result<i64,String>' is_okay is_ok
told 'fn main() { let s = "abc".to_string(); println!("{}", s.uppercase()); }' String uppercase to_uppercase
told 'fn main() { let t = (1, 2); println!("{}", t.first()); }' '(i64,i64)' first ''
told 'use std::collections::HashMap; fn main() { let mut m: HashMap<String, i64> = HashMap::new(); m.put("a".to_string(), 1); println!("{}", m.len()); }' 'HashMap<String, i64>' put ''
told 'fn main() { let v = vec![1, 2]; let w: Vec<i64> = v.iter().map(|x| x.doubled()).collect(); println!("{:?}", w); }' i64 doubled ''
echo "ok   $count unknown methods are named by a check"
