#!/usr/bin/env bash
# A program that is long enough to be compiled in parts: what a `static` and a `thread_local!` hold is there once, whatever part asks for it.
set -euo pipefail
cd "$(dirname "$0")/../.."
clack="${CLACK:-build/clack}"; tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT; export CLACK_CACHE_DIR="$tmp/cache"
python3 - "$tmp/long.cl" <<'P'
import sys
o = ["use std::sync::{LazyLock, Mutex, atomic::{AtomicU64, Ordering}}; use std::cell::Cell;",
     'static COUNT: AtomicU64 = AtomicU64::new(0); static ALL: LazyLock<Mutex<Vec<u64>>> = LazyLock::new(|| { println!("made once"); Mutex::new(Vec::new()) });',
     'thread_local! { static HERE: Cell<u64> = Cell::new(0); } static NAME: LazyLock<String> = LazyLock::new(|| format!("n{}", 1)); fn name() -> &\'static String { &NAME }']
for i in range(700):
    o.append(f'fn f{i}(n: u64) -> u64 {{ COUNT.fetch_add(1, Ordering::Relaxed); HERE.with(|h| h.set(h.get() + 1)); let mut v = ALL.lock().unwrap(); v.push(n + {i}); let t: Vec<String> = v.iter().rev().take(2).map(|x| format!("{{x}}-{i}")).collect(); t.join(",").len() as u64 + name().len() as u64 }}')
o.append("fn main() { let mut n = 0;" + "".join(f" n += f{i}(n);" for i in range(700)) + ' println!("{n} {} {} {}", COUNT.load(Ordering::Relaxed), ALL.lock().unwrap().len(), HERE.with(|h| h.get())); }')
open(sys.argv[1], "w").write("\n".join(o) + "\n")
P
printf 'made once\n13276 700 700 700\n' > "$tmp/want"   # what rustc's program prints
for how in "" --release; do
  "$clack" build -v $how -o "$tmp/long" "$tmp/long.cl" > "$tmp/said" 2>&1 || { tail -5 "$tmp/said"; exit 1; }
  [ -z "$how" ] || grep -q 'part1\.o\|unit1\.o' "$tmp/said" || { echo "not compiled in parts"; exit 1; }
  if grep 'warning:' "$tmp/said"; then exit 1; fi
  "$tmp/long" > "$tmp/got"; diff "$tmp/want" "$tmp/got"
done
echo "a long program has one of each static"
