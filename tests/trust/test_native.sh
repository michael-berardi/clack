#!/usr/bin/env bash
# What the programs that Clack builds pass on: the signals of the commands they start, and no path of the machine they were built on.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
clack=$(cd "$(dirname "$clack")" && pwd)/$(basename "$clack")
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-native.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
tmp=$(cd "$tmp" && pwd -P)
# A program started with SIGPIPE ignored (by Python, a daemon, a CI runner) does not hand that on to its commands.
cat > "$tmp/pipes.cl" <<'CL'
fn main() {
    let line = "yes | head -1";
    let run = std::process::run("sh", vec!["-c", line]);
    println!("run {} {}{}", run.exit_code, run.stdout.trim(), run.stderr);
    let timed = std::process::run_timeout("sh", vec!["-c", line], "", 20000);
    println!("timed {} {}{}", timed.exit_code, timed.stdout.trim(), timed.stderr);
    println!("shell {}", std::process::shell("test -z \"$( { yes | head -1 >/dev/null; } 2>&1 )\""));
    let h = std::process::pipe_spawn("sh", vec!["-c", "yes 2>&1 | head -1; test -z \"$( { yes | head -1 >/dev/null; } 2>&1 )\""]);
    println!("pipe {}", std::process::pipe_read_line(h, 20000).unwrap());
    println!("wait {}", std::process::pipe_wait(h));
    println!("signal {}", std::process::shell("kill -INT $$"));
    println!("status {}", std::process::shell("exit 7"));
}
CL
"$clack" build -o "$tmp/pipes" "$tmp/pipes.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
printf 'run 0 y\ntimed 0 y\nshell 0\npipe y\nwait 0\nsignal 130\nstatus 7\n' > "$tmp/want"
"$tmp/pipes" | diff "$tmp/want" - && echo "ok   commands with a pipe"
(trap '' PIPE; "$tmp/pipes") | diff "$tmp/want" - && echo "ok   the same when the program was started with SIGPIPE ignored"

# A program that is started does not hold open what another one reads from: that one sees the end of its input.
cat > "$tmp/two.cl" <<'CL'
use std::process;
fn main() {
    let a = process::pipe_spawn("/bin/cat", Vec::new(), ""); let b = process::pipe_spawn("/bin/cat", Vec::new(), "");
    process::pipe_close_stdin(a);
    println!("{}", process::pipe_wait(a));
    process::pipe_kill(b);
}
CL
"$clack" build -o "$tmp/two" "$tmp/two.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
[ "$(perl -e 'alarm 120; exec @ARGV' "$tmp/two" 2>/dev/null)" = 0 ] || { echo "FAIL the end of the input never came"; exit 1; }
echo "ok   two commands with pipes"

# A release binary names neither the cache, nor the folder of the project, nor the user.
mkdir -p "$tmp/home/proj/src" "$tmp/home/proj/csrc" "$tmp/home/cache"
cat > "$tmp/home/proj/clack.toml" <<'T'
[package]
name = "proj"
version = "0.1.0"
c_sources = ["csrc/x.c"]
T
cat > "$tmp/home/proj/csrc/x.h" <<'C'
#include <stdio.h>
static inline void where(void) { puts(__FILE__); }
C
printf '#include <stdio.h>\n#include "x.h"\nint xadd(int a) { puts(__FILE__); where(); return a + 1; }\n' > "$tmp/home/proj/csrc/x.c"
cat > "$tmp/home/proj/src/main.cl" <<'CL'
#[axiom]
extern "C" fn xadd(a: i32) -> i32;
fn main() {
    let v: Vec<f32> = vec![1.0, 2.0];
    let i = unsafe { xadd(0) };
    println!("{} {}", v[i], std::ml::dot_f32(&v, &v));
}
CL
leaks() {  # what, binary; `.clack-1234-..` is a folder of the cache, `%s.clack-XXXXXX` only the pattern of a name
  local found; found=$(LC_ALL=C strings -a "$2" | LC_ALL=C grep -F -e "$tmp" -e "$HOME/" -e '.clack-' | LC_ALL=C grep -v '^%s\.clack-XXXXXX$' || true)
  if [ -n "$found" ]; then echo "FAIL $1"; echo "$found"; exit 1; fi
  echo "ok   $1"
}
export CLACK_CACHE_DIR="$tmp/home/cache"
"$clack" build --release -o "$tmp/abs" "$tmp/home/proj" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
leaks "no path of this machine in a project built by its absolute path" "$tmp/abs"
printf 'csrc/x.c\n%s\n2 5\n' "$("$tmp/abs" | sed -n 2p)" > "$tmp/want"
"$tmp/abs" | diff "$tmp/want" - && case $(sed -n 2p "$tmp/want") in /*) echo "FAIL __FILE__ of a header"; exit 1;; *csrc/x.h) echo "ok   __FILE__ in the project's C is its name in the project";; *) echo "FAIL __FILE__ of a header"; exit 1;; esac
(cd "$tmp/home/proj" && "$clack" build --release -o "$tmp/rel" . > "$tmp/log" 2>&1) || { cat "$tmp/log"; exit 1; }
leaks "nor in one built from its own folder" "$tmp/rel"
printf 'fn main() { let v = vec![1]; let i = std::env::args().len() + 5; println!("{}", v[i]); }\n' > "$tmp/home/one.cl"
"$clack" build --release -o "$tmp/one" "$tmp/home/one.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
leaks "nor in a single file built by its absolute path" "$tmp/one"
if "$tmp/one" > "$tmp/log" 2>&1 || ! grep -q 'one\.cl' "$tmp/log"; then echo "FAIL a panic still names the file"; cat "$tmp/log"; exit 1; else echo "ok   a panic still names the file"; fi

# A method of a String either works or is refused by `clack check`, never by the C compiler.
cat > "$tmp/strings.cl" <<'CL'
fn last(p: &String) -> i64 { p.rfind("/") }
fn main() {
    let s = String::from("a/b/c");
    println!("{} {} {} {} {}", s.rfind("/"), s.rfind("x"), s.rfind("a/b/c"), s.rfind(""), String::from("").rfind(""));
    println!("{} {} {}", s.rfind("a/b/c/d"), last(&s), s.rfind('b'));
    let k: Option<usize> = s.rfind("q");
    println!("{} {} {}", k.is_none(), s.rfind("b").unwrap(), s.find("/"));
}
CL
"$clack" run "$tmp/strings.cl" > "$tmp/got" 2>&1 || { cat "$tmp/got"; exit 1; }
printf '3 -1 0 5 0\n-1 3 2\ntrue 2 1\n' | diff - "$tmp/got" && echo "ok   rfind"
refused() {  # what, error, command, body
  printf 'fn main() { %s }\n' "$4" > "$tmp/p.cl"
  if "$clack" $3 "$tmp/p.cl" > "$tmp/log" 2>&1 || ! grep -q "$2" "$tmp/log" || grep -q 'clack_str' "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; else echo "ok   $1"; fi
}
refused "a method that a String does not have" CL3009 check 'let s = String::from("a"); println!("{}", s.char_at(1));'
refused "one with too few arguments" CL3006 check 'let s = String::from("a"); println!("{}", s.replace("a"));'
refused "one on a String of inferred type" CL6001 build 'let o = Some(String::from("a")); let s = o.unwrap(); println!("{}", s.char_at(1));'
