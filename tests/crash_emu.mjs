// An exception of the core while the radio sends or receives: the transmitter is off at once (it used to stay on until the
// watchdog's restart, about 8 s), it is noted for the next start, and the handlers are still there after IRQ_Init, which
// Bluetooth's start calls (they were gone from there on, and no crash was noted).
//   node tests/crash_emu.mjs [build/fw]
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { PYTHON, ISA } from './python.mjs';

const DIR = process.argv[2] || 'build/fw';
let bad = 0;
const check = (ok, what) => { bad += !ok; console.log((ok ? 'ok    ' : 'FAIL  ') + what); };

const run = (vec, tx, reset) => new Promise(done => {
  const p = spawn(PYTHON, ['emu/boot_chain.py', '--dir', DIR, '--isa', ISA, '--serve', '--calib', '--tones'], { stdio: ['pipe', 'pipe', 'inherit'] });
  const ev = [], script = { 900: tx ? 'PTT a 4000' : 'ping', 901: `EXC ${vec} 900${reset ? ' 1' : ''}` };
  let n = 0;
  const t = setTimeout(() => p.kill(), 60000);
  p.stdin.on('error', () => 0);
  createInterface({ input: p.stdout }).on('line', l => {
    if (l === '.')
      p.stdin.write((script[++n] || 'ping') + '\n');
    else if (l.startsWith('#exc'))
      ev.push(l);
  });
  p.on('exit', () => { clearTimeout(t); done(ev); });
});

await Promise.all([[0, true, false], [1, true, true], [2, false, true]].map(async ([vec, tx, reset]) => {
  const ev = await run(vec, tx, reset), name = `exception ${vec}, ${tx ? 'sending' : 'receiving'}${reset ? ', the table reset before' : ''}: `;
  check((ev[0] === '#exc-table') === reset, name + 'IRQ_Init before');
  if (reset)
    ev.shift();
  const w = (ev[0] || '').split(' ');
  check(w[3] === 'handler', name + 'a handler is there');
  check(tx ? w[4] === 'C1FE' && w[5] !== '007F' : w[4] === 'BFF1', name + `the radio was at it (${w[4]} ${w[5]})`);
  check(ev[2] === '#exc-bk 36 007F' && ev[3] === '#exc-bk 30 0000', name + 'the amplifier off first, then all of the chip');
  check(new RegExp(`^#exc-note ${vec} 1e`).test(ev[1] || ''), name + 'noted: ' + ev[1]);
}));
console.log(bad ? `${bad} FAILED` : 'crash_emu: all passed');
process.exit(bad ? 1 : 0);
