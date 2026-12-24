#!/usr/bin/env python3
"""Two arms of a join!, one of which changes what the other uses: accepted or refused as by rustc, whose answers stand here and are asked for again
where there is a rustc. There a function that takes two futures stands for join!, which borrows in the same way.
usage: gen_arms.py CLACK"""
import os, shutil, subprocess, sys, tempfile
R='''use std::future::Future;
async fn id(n: i32) -> i32 { n }
async fn up(n: &mut i32) -> i32 { *n += 1; *n }
async fn see(n: &i32) -> i32 { *n }
#[derive(Clone, Copy)] struct P { x: i32, y: i32 }
'''
join='fn join<A: Future, B: Future>(_a: A, _b: B) {}\n'
cases={
 'read after': (False, 'join(async { a += 1; }, async { println!("{}", a); });'),
 'read before': (False, 'join(async { println!("{}", a); }, async { a += 1; });'),
 'copy before': (True, 'join(id(a), async { a += 1; });'),
 'copy after': (False, 'join(async { a += 1; }, id(a));'),
 'moved before': (True, 'join(async move { println!("{}", a); }, async { a += 1; });'),
 'moved after': (False, 'join(async { a += 1; }, async move { println!("{}", a); });'),
 'own copy changed': (True, 'join(async move { a += 1; }, async { println!("{}", a); });'),
 'own copy changed after': (True, 'join(async { println!("{}", a); }, async move { a += 1; });'),
 'up and see': (False, 'join(up(&mut a), see(&a));'),
 'up and id': (False, 'join(up(&mut a), id(a));'),
 'id and up': (True, 'join(id(a), up(&mut a));'),
 'both read': (True, 'join(async { println!("{}", a); }, async { println!("{}", a + 1); });'),
 'two fields': (True, 'join(async { p.x += 1; }, async { println!("{}", p.y); });'),
 'one field': (False, 'join(async { p.x += 1; }, async { println!("{}", p.x); });'),
 'whole and field': (False, 'join(async { p.x += 1; }, async { let q = p; println!("{}", q.y); });'),
 'other variable': (True, 'join(async { a += 1; }, async { println!("{}", b); });'),
}

def main():
    clack = os.path.abspath(sys.argv[1]); tmp = tempfile.mkdtemp(prefix='clack-arms.'); bad = 0
    env = dict(os.environ, CLACK_CACHE_DIR=tmp + '/cache'); rustc = shutil.which('rustc')
    try:
        for name, (good, arms) in cases.items():
            body = 'let mut a = 1; let mut b = 2; let mut p = P { x: 1, y: 2 }; %s println!("{} {} {}", a, b, p.x + p.y);'
            open(tmp + '/a.rs', 'w').write(R + join + 'fn main() { ' + body % arms + ' }\n')
            open(tmp + '/a.cl', 'w').write(R + '#[tokio::main] async fn main() { ' + body % arms.replace('join(', 'tokio::join!(', 1) + ' }\n')
            if rustc and (subprocess.run([rustc, '-A', 'warnings', '--edition', '2021', '-o', tmp + '/r', tmp + '/a.rs'], capture_output=True).returncode == 0) != good:
                bad += 1; print('FAIL', name, ': rustc says otherwise')
            r = subprocess.run([clack, 'build', '-o', tmp + '/c', tmp + '/a.cl'], capture_output=True, text=True, env=env); said = r.stdout + r.stderr
            if (r.returncode == 0) != good or (not good and 'error[CL4004]' not in said): bad += 1; print('FAIL', name, ':', said[:300] or 'accepted')
    finally: shutil.rmtree(tmp, ignore_errors=True)
    print('FAIL' if bad else 'ok  ', f'{len(cases)} pairs of arms are accepted or refused as in Rust'); sys.exit(bad > 0)
main()
