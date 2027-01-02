#!/usr/bin/env bash
# std::regex: what is found, groups, text that is not ASCII, empty matches, and that no pattern takes more than linear time. Each in a
# debug build and with --release.   OLD=<another clack> tests/trust/test_regex_perf.sh   also prints how much faster this one is.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-${1:-$root/build/clack}}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-regex.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" NO_COLOR=1
cd "$tmp"
fail() { echo "FAIL $*"; exit 1; }

cat > right.cl <<'CL'
fn all(p: &str, t: &str, want: &str) { let got = std::regex::find_all(p, t).join("|"); assert!(got == want, "find_all {} in {}: {}", p, t, got); }
fn first(p: &str, t: &str, want: &str) {
    let got = std::regex::find(p, t);
    let said = match got { Some(s) => format!("<{}>", s), None => "none".to_string() };
    assert!(said == want, "find {} in {}: {}", p, t, said);
    assert_eq!(std::regex::is_match(p, t), want != "none");
}
fn groups(p: &str, t: &str, want: &str) {
    let got = match std::regex::captures(p, t) { Some(g) => format!("{}:{}", g.len(), g.join("|")), None => "none".to_string() };
    assert!(got == want, "captures {} in {}: {}", p, t, got);
}
fn swap(p: &str, t: &str, with: &str, want: &str) { let got = std::regex::replace_all(p, t, with); assert!(got == want, "replace_all {} in {}: {}", p, t, got); }
fn main() {
    /* find, and the leftmost-longest match that replace_all always had */
    first("[0-9]+", "ab 123 c45", "<123>"); first("z", "abc", "none"); first("x*", "abc", "<>"); first("", "", "<>");
    first("a|ab", "xab", "<ab>"); first("^b", "ab", "none"); first("b$", "ab", "<b>"); first("^$", "", "<>"); first("$^", "", "<>"); first("^$", "a", "none");
    first("ERROR", "an ERRORERROR", "<ERROR>"); first("(ERROR|WARN)[^ ]*", "x WARNING: y", "<WARNING:>"); first("abcd|c", "abcd", "<abcd>");
    first("(", "(", "none"); first("a**", "a", "none"); first("[", "[", "none"); first("\\.", "a.b", "<.>");
    all("[0-9]+", "1 22 x333", "1|22|333"); all("z", "abc", ""); all("\\w+", "hey, you_2!", "hey|you_2"); all("a|ab", "abaab", "ab|a|ab");
    assert_eq!(std::regex::find_all("x*", "axxb").len(), 3); assert_eq!(std::regex::find_all("$", "ab").len(), 1); assert_eq!(std::regex::find_all("^a", "aaa").len(), 1);
    /* groups: 0 is the whole match, a group that took no part is empty */
    groups("(\\w+)@(\\w+)(\\.com)?", "hi joe@site now", "4:joe@site|joe|site|"); groups("x(y)", "none", "none"); groups("abc", "zabc", "1:abc");
    groups("(a)|(b)", "b", "3:b||b"); groups("((a)(b(c)))d", "xabcd", "5:abcd|abc|a|bc|c"); groups("(a|b)*c", "zabac", "2:abac|a"); groups("(ab){2}", "abab", "2:abab|ab");
    groups("(a*)(a*)", "aaa", "3:aaa|aaa|"); groups("([0-9]{4})-([0-9]{2})", "on 2027-01-02", "3:2027-01|2027|01"); groups("(a*)*", "aa", "2:aa|aa"); groups("x(a)", "xa", "2:xa|a");
    groups("^(.)(.*)$", "é漢字", "3:é漢字|é|漢字"); groups("(x)?(y)?", "", "3:||"); groups("(a){0}b", "ab", "2:b|");
    /* not ASCII */
    all("[à-ÿ]+", "aéèb ÿ", "éè|ÿ"); all(".", "é漢😀", "é|漢|😀"); first("漢+", "x漢漢y", "<漢漢>"); first("[^a]", "a😀", "<😀>"); all("é", "éaé", "é|é"); all("\\w", "éa", "a");
    swap("x*", "aéxb", "-", "-a-é-b-"); swap(".", "漢字", "é", "éé"); swap("字", "漢字", "", "漢");
    /* replace_all */
    swap("[0-9]+", "a1b22c", "#", "a#b#c"); swap("z", "abc", "!", "abc"); swap("", "ab", "-", "-a-b-"); swap("a*", "baac", "-", "-b-c-"); swap("^a", "aa", "b", "ba"); swap("a$", "aa", "b", "ab");
    swap("(a)", "a", "$1", "$1"); swap("a", "aaa", "longer", "longerlongerlonger"); swap("a+", "aaa", "", "");
    /* what comes back lives on when the text is gone */
    let kept = { let t = "k=".to_string() + "v1 k=v2"; std::regex::find_all("v[0-9]", &t) }; assert_eq!(kept.join(","), "v1,v2");
    /* as a Result, and without a match */
    let r: Result<Vec<String>, String> = std::regex::captures("q", "a"); assert!(r.is_err());
    if let Some(s) = std::regex::find("q", "a") { panic!("{}", s); }
    /* more patterns than are kept, each of them more than once, and long ones */
    for round in 0..3 { for i in 0..100 { let p = format!("^k{}(x|y)+{}$", i, round); assert!(std::regex::is_match(&p, &format!("k{}xyx{}", i, round))); assert!(!std::regex::is_match(&p, &format!("k{}xyx{}", i + 1, round))); } }
    for i in 0..30 { let p = format!("([a-z]{{1000}}){{9}}{}", i); assert!(!std::regex::is_match(&p, "abc")); }
    /* more kinds of characters than the DFA has room for */
    let mut many = "(".to_string(); for i in 0..1200u32 { if i > 0 { many.push('|'); } many.push(char::from_u32(0x4e00 + i * 2).unwrap()); } many.push_str(")x");
    first(&many, "a一x", "<一x>"); first(&many, "a丁x", "none"); groups(&many, "a一x", "2:一x|一"); all(&many, "一x丁x丄x", "一x|丄x");
    /* each thread has its own */
    let at: Vec<_> = (0..8).map(|n: i64| std::thread::spawn(move || { let mut c = 0; for i in 0..200 { if std::regex::is_match(&format!("^{}$", i % 40), &format!("{}", n * 5 + i % 7)) { c += 1; } } c })).collect();
    let mut sum = 0; for t in at { sum += t.join().unwrap(); } assert!(sum > 0);
    println!("right");
}
CL

# Time that grows with the text only. Each pattern here takes a backtracking engine for ever, or reads the rest of the text again from
# every place in it. Twice the text is given a wide margin over twice the time; the cap ends what is not linear.
cat > linear.cl <<'CL'
fn took(n: usize, p: &str, piece: &str, tail: &str) -> i64 {
    let t = piece.repeat(n) + tail; let mut best = i64::MAX;
    for _ in 0..3 {
        let start = std::time::monotonic_ns();
        let is = std::regex::is_match(p, &t); let all = std::regex::find_all(p, &t); let g = std::regex::captures(p, &t); let r = std::regex::replace_all(p, &t, "");
        assert_eq!(is, all.len() > 0); assert_eq!(is, g.is_some()); let mut cut = 0; for one in all.iter() { cut += one.len(); } assert_eq!(r.len() + cut, t.len());
        best = best.min(std::time::monotonic_ns() - start);
    }
    best
}
fn main() {
    let cases = [("(a+)+$", "a", "b"), ("(a|aa)+$", "a", "b"), ("(a*)*b", "a", ""), ("(.*)(.*)(.*)(.*)x", "a", ""), ("a|a*b", "a", ""), ("a|a.*zb", "a", ""), ("(a?){30}a{30}b", "a", ""), ("[a-z]+@[a-z]+", "abcdefgh", ""),
        (".*error.*", "a line of text with nothing in it\n", "error\n"), ("(x+x+)+y", "x", ""), ("(a|b)*a(a|b){12}c", "abbab", ""), ("a*b|é", "aé", "")];
    for (p, piece, tail) in cases {
        let n = 60000 / piece.len(); let small = took(n, p, piece, tail); let big = took(n * 4, p, piece, tail);
        assert!(big < small * 12 + 20000000, "not linear: {}: {} ns, then {} ns for 4 times the text", p, small, big);
    }
    println!("linear");
}
CL

cat > speed.cl <<'CL'
fn show(name: &str, start: i64, count: i64) { println!("{} {} {}", name, std::time::monotonic_ns() - start, count); }
fn main() {
    let mut log = String::new();
    for i in 0..60000 { if i % 500 == 7 { log.push_str(&format!("2027-01-02T10:00:{} ERROR db timeout user={} ms={}\n", i % 60, i, i * 7)); } else { log.push_str(&format!("2027-01-02T10:00:{} INFO served /api/items/{} in {} ms\n", i % 60, i, i % 90)); } }
    let lines = log.lines().map(|l| l.to_string()).collect::<Vec<String>>();
    let mut n = 0;
    let t = std::time::monotonic_ns(); for i in 0..60000 { if std::regex::is_match("^[a-z]+-[0-9]+$", if i % 2 == 0 { "clack-2026" } else { "CLACK" }) { n += 1; } } show("is_match_repeated_short", t, n);
    n = 0; let t = std::time::monotonic_ns(); for i in 0..2000 { if std::regex::is_match("([a-z]{1000}){9}", "abc") { n += 1; } } show("is_match_repeated_big", t, n);
    n = 0; let t = std::time::monotonic_ns(); for l in lines.iter() { if std::regex::is_match("ERROR .*user=[0-9]+", l) { n += 1; } } show("is_match_log_by_line", t, n);
    n = 0; let t = std::time::monotonic_ns(); for l in lines.iter() { if std::regex::is_match("(ERROR|WARN) [a-z]+ timeout", l) { n += 1; } } show("is_match_log_alternation", t, n);
    let t = std::time::monotonic_ns(); let is = std::regex::is_match("FATAL [a-z]+", &log); show("is_match_log_whole_none", t, if is { 1 } else { 0 });
    let t = std::time::monotonic_ns(); let is = std::regex::is_match("[0-9]+ms[a-z]", &log); show("is_match_log_whole_dfa", t, if is { 1 } else { 0 });
    let t = std::time::monotonic_ns(); let r = std::regex::replace_all("user=[0-9]+", &log, "user=*"); show("replace_all_log_rare", t, r.len() as i64);
    let t = std::time::monotonic_ns(); let r = std::regex::replace_all("[0-9]+", &log, "#"); show("replace_all_log_dense", t, r.len() as i64);
    n = 0; let t = std::time::monotonic_ns(); for l in lines.iter() { n += std::regex::replace_all("[0-9]+ ms", l, "N ms").len() as i64; } show("replace_all_by_line", t, n);
    let a = "a".repeat(200000); let t = std::time::monotonic_ns(); let is = std::regex::is_match("(a+)+b", &a); show("redos_no_literal_in_text", t, if is { 1 } else { 0 });
    let t = std::time::monotonic_ns(); let is = std::regex::is_match("(a|aa)+$", &(a + "b")); show("redos_alternation", t, if is { 1 } else { 0 });
}
CL

for mode in "" --release; do
  for p in right linear speed; do "$clack" build $mode -o "$p" "$p.cl" > log 2>&1 || { cat log; fail "$p does not build $mode"; }; done
  [ "$(./right 2>&1 | tail -1)" = right ] || { ./right 2>&1 | tail -3; fail "results $mode"; }
  [ "$(./linear 2>&1 | tail -1)" = linear ] || { ./linear 2>&1 | tail -3; fail "linear time $mode"; }
  for i in 1 2 3; do ./speed; done | awk '!($1 in t) || $2 < t[$1] { t[$1] = $2 } { n[$1] = $3; if (!s[$1]++) o[++k] = $1 } END { for (i = 1; i <= k; i++) print o[i], t[o[i]], n[o[i]] }' > new.txt
  # The pattern is not compiled again and again: this one alone takes over 100 us to compile, so 2000 times would be 200 ms and more.
  awk '$1 == "is_match_repeated_big" && $2 > 60000000 { bad = 1 } END { exit bad }' new.txt || { cat new.txt; fail "a pattern used again is slow $mode"; }
  if [ -n "${OLD:-}" ]; then
    "$OLD" build $mode -o old speed.cl > log 2>&1 || { cat log; fail "OLD does not build"; }
    for i in 1 2 3; do ./old; done | awk '!($1 in t) || $2 < t[$1] { t[$1] = $2 } { n[$1] = $3; if (!s[$1]++) o[++k] = $1 } END { for (i = 1; i <= k; i++) print o[i], t[o[i]], n[o[i]] }' > old.txt
    echo "${mode:-debug}: best of 3, ms"
    paste -d' ' old.txt new.txt | awk '{ printf "  %-26s %10.3f -> %8.3f  %7.1fx\n", $1, $2 / 1e6, $5 / 1e6, $2 / $5; if ($3 != $6) { print "FAIL another result: " $1; bad = 1 } } END { exit bad }'
  fi
  echo "ok   regex ${mode:-debug}"
done

if command -v leaks > /dev/null; then
  "$clack" build -o right right.cl > log 2>&1
  leaks --atExit -- ./right > leaks.txt 2>&1 || true
  grep -q " 0 leaks for 0 total leaked bytes" leaks.txt || { grep 'leaks for' leaks.txt; fail "leaks"; }
  echo "ok   regex leaks"
fi

for asked in 'std::regex::Regex::new("a")' 'regex::Regex::new("a").unwrap()' 'Regex::new("a")'; do
  echo "fn main() { let r = $asked; }" > m.cl
  if "$clack" check m.cl > err 2>&1; then fail "accepted $asked"; fi
  for f in is_match find find_all captures replace_all; do grep -qF "std::regex::$f(" err || { cat err; fail "$asked does not point to $f"; }; done
done
echo "ok   regex Regex::new says what to use"
