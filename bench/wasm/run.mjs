// The kernels of bench.cl beside other modules with the same functions: node run.mjs <folder with the inputs> name=module.wasm ...
// Every module gets the same bytes and must give the pinned answer; what counts is processor time, the modules in turns, 25 samples each.
import {readFileSync} from 'node:fs'; import {gzipSync} from 'node:zlib'; import {createHash} from 'node:crypto';
const kernels = [['csv_parse', 'csv_18k.csv', 13248063396657084256n], ['csv_count', 'csv_18k.csv', 17577162451458092539n], ['regex_teddy', 'regex_corpus.txt', 16875476589529824599n],
  ['json_ndjson', 'ndjson_64k.ndjson', 1914450096090144537n], ['blake3', 'rand_4mb.bin', 10519852384278614064n], ['sha256', 'rand_4mb.bin', 4850105615561900680n]];
const P = 0x100000001b3n, u64 = (x) => BigInt.asUintN(64, x), [folder, ...given] = process.argv.slice(2), seen = new Set();
const fold = (answer, seed, rounds) => { let h = 0n; for (let i = 0n; i < rounds; ++i) h = u64(h * P) ^ answer ^ seed ^ i; return h; };
const modules = given.map((g) => {
  const [name, path] = g.split('='), bytes = readFileSync(path), module = new WebAssembly.Module(bytes), sum = createHash('sha256').update(bytes).digest('hex');
  if (WebAssembly.Module.imports(module).length || WebAssembly.Module.customSections(module, 'name').length) throw new Error(`${name} has imports or names`);
  if (seen.has(sum)) throw new Error(`${name} is given twice`); seen.add(sum);
  console.log(`${name}: ${bytes.length} bytes, ${gzipSync(bytes, {level: 9}).length} with gzip`);
  return {name, own: new WebAssembly.Instance(module, {}).exports};
});
const spent = (f, n) => { const from = process.cpuUsage(); for (let i = 0; i < n; ++i) f(); const t = process.cpuUsage(from); return (t.user + t.system) / 1000 / n; };
for (const [kernel, file, answer] of kernels) {
  const data = readFileSync(`${folder}/${file}`), runs = modules.map(({name, own}) => {
    const f = own[Object.keys(own).find((k) => k.startsWith(`b_bench_${kernel}`))], room = own.clack_alloc ?? own.bench_alloc ?? ((n) => own.blood_alloc(n, 16)), at = Number(room(data.length));
    new Uint8Array(own.memory.buffer).set(data, at);
    for (const [seed, rounds] of [[0, 1], [7, 3]]) if (u64(f(at, data.length, seed, rounds)) !== fold(answer, BigInt(seed), BigInt(rounds))) throw new Error(`${name}: wrong answer for ${kernel}`);
    const once = () => f(at, data.length, 0, 1); spent(once, 5);
    let n = 1; while (spent(once, n) * n < 25) n *= 2;
    return {name, once, n, took: []};
  });
  for (let i = 0; i < 25; ++i) for (const r of i & 1 ? [...runs].reverse() : runs) r.took.push(spent(r.once, r.n));
  console.log(kernel.padEnd(12), runs.map((r) => { r.took.sort((a, b) => a - b); return `${r.name} ${r.took[12].toFixed(3)} ms (least ${r.took[0].toFixed(3)})`; }).join('  '));
}
