// What crosses the border of a module, through the loader that Clack writes: node abi.mjs <folder with abi.mjs and abi.wasm>
import {readFileSync} from 'node:fs'; import {pathToFileURL} from 'node:url'; import assert from 'node:assert/strict';
const at = pathToFileURL(process.argv[2] + '/'), {load} = await import(new URL('loader.mjs', at)); const log = [];
const host = {host_log: (t) => log.push(t), host_add: (a, b, c, d, e, f) => { assert.deepEqual([a, b, c, d, e, f], [-1, 1n << 40n, 0.5, true, 'z', 7]); return 42.25; }, host_name: (n) => 'näme' + n,
  host_bytes: (b) => { assert.ok(b instanceof Uint8Array); return Array.from(b, (x) => x * 2); }, host_fill: (f) => { assert.ok(f instanceof Float64Array); f[1] = 9.5; }, host_yes: (b) => !b,
  host_c: (t, p, n) => { assert.equal(t, 'till nul'); assert.equal(n, 3); return p > 0 ? 5 : 0; }, host_at: (p, n) => { assert.ok(p > 0 && n === 3); return 2n ** 64n - 1n; }};
const m = await load(null, host), bytes = readFileSync(new URL('abi.wasm', at));
assert.deepEqual([...new Set(WebAssembly.Module.imports(new WebAssembly.Module(bytes)).map((i) => i.module + '.' + i.name))].sort(), ['env.host_add', 'env.host_at', 'env.host_bytes', 'env.host_c', 'env.host_fill', 'env.host_log', 'env.host_name', 'env.host_yes']);
assert.equal(m.numbers(-128, 255, -32768, 65535, -2147483648, 4294967295), -128n + 255n - 32768n + 65535n - 2147483648n + 4294967295n);
assert.equal(m.small(127), -128); assert.equal(m.big(2n ** 64n - 1n, -1n), 0n); assert.equal(m.big(5, 0), 5n); assert.equal(m.sizes(7, -9), -2);
assert.equal(m.floats(1.5, 3), 4.5); assert.equal(m.single(9), 3); assert.equal(m.next('a', true), 'b'); assert.equal(m.next('😀', false), '😀'); assert.equal(m.not(true), false);
assert.equal(m.greet('Zoë 😀'), 'Hello, Zoë 😀! 9'); assert.equal(m.greet(''), 'Hello, ! 0'); assert.equal(m.fixed(), 'always the same'); assert.equal(m.same('x'.repeat(100000)).length, 100000); assert.equal(m.same(''), '');
assert.deepEqual(m.doubled([1, 2.5]), new Float64Array([2, 5])); assert.deepEqual(m.doubled([]), new Float64Array(0)); assert.deepEqual(m.sorted([3, -1, 2]), new Int32Array([-1, 2, 3]));
const f = new Float32Array([1, 2, 3]); m.scale(f.subarray(1), 10); assert.deepEqual(f, new Float32Array([1, 20, 30])); assert.equal(m.total([1n, 2n ** 40n]), 2n ** 40n + 1n);
assert.equal(m.words('b a b  c a b'), 'a=2,b=3,c=1'); assert.equal(m.threads(), 45n);
assert.equal(m.calls(), '42.25 näme3 [2, 4, 510] [1.0, 9.5] true 5 18446744073709551615'); assert.deepEqual(log, ['from inside: ü']);
const pages = () => m.instance.exports.memory.buffer.byteLength; m.same('y'.repeat(100000)); const before = pages(); for (let i = 0; i < 3000; ++i) { m.same('y'.repeat(100000)); m.words('some words to count'); } assert.equal(pages(), before, 'memory is given back');
for (const [f, what] of [[() => m.small(200), /whole number from -128 to 127/], [() => m.small(1.5), /1\.5/], [() => m.big(-1, 0), /64 bits/], [() => m.next('ab', true), /one character/], [() => m.greet(5), /takes a string/], [() => m.scale([1], 2), /Float32Array/], [() => m.sorted([1.5]), /Int32Array/], [() => m.floats('1', 2), /no number/]]) assert.throws(f, {message: what});
assert.equal(m.mathy(1.25), `${Math.sin(1.25)} ${1.25 ** 2.5} ${Math.log(1.25)} 3.490`);
assert.throws(() => m.divide(1, 0), /division by zero/); assert.throws(() => m.divide(1, 1), /has stopped/);
for (const [name, args, what] of [['picks', [[1, 2], 2], /index|bounds/], ['refuses', ['cats'], /no cats here/], ['deep', [100000000n], /stack|memory/i], ['divide', [-2147483648, -1], /overflow/]]) { const fresh = await load(bytes, host); assert.throws(() => fresh[name](...args), what); }
await assert.rejects(load(bytes, {}), /needs a function host_add|needs a function host_/); 
{ const raw = new WebAssembly.Instance(new WebAssembly.Module(bytes), {env: new Proxy({}, {get: () => () => 0})}).exports, p = raw.clack_alloc(2); new Uint8Array(raw.memory.buffer, p, 2).set([0xff, 0xfe]);
  assert.throws(() => raw.greet(p, 2), WebAssembly.RuntimeError); const at = raw.clack_message(), all = new Uint8Array(raw.memory.buffer); assert.match(Buffer.from(all.subarray(at, all.indexOf(0, at))).toString(), /not UTF-8/); }
{ const m = await load(bytes, host); assert.equal(m.same('\ufeffa'), '\ufeffa'); assert.equal(m.named('abc', [1, 2.5], 3, 4), 13.5); assert.ok(Number.isNaN(m.doubled([NaN])[0]));
assert.throws(() => m.sorted([NaN]), /NaN has no place in a Int32Array/); assert.throws(() => m.doubled(['3']), /has no place in a Float64Array/); assert.throws(() => m.doubled(new DataView(new ArrayBuffer(8))), /takes a Float64Array/); }
{ const n = await load(bytes, {...host, host_fill: (f) => { n.more_memory(50000000); f[1] = 7.5; }}); assert.equal(n.filled(), 7.5, 'memory grew while the host had the list'); }
{ const n = await load(bytes, {...host, host_fill: () => { throw new Error('not today'); }}); assert.throws(() => n.filled(), {message: 'not today'}); assert.throws(() => n.fixed(), /has stopped: its host threw Error: not today/); }
console.log('abi fine');
