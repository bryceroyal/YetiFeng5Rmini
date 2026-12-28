// RX METER in the built image in the emulator: BARS as before; DBM shows the level while something is received or the
// monitor is open, and the time since the last reception otherwise; kept over power-off beside SINGLE VFO.
//   node tests/rxmeter_emu.mjs
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { LineLink } from '../web/lib/remote.js';
import { readConf, readSection, readOptions, putSetting } from '../web/lib/settings.js';
import { PYTHON, ISA } from './python.mjs';

let bad = 0;
const check = (ok, what) => { bad += !ok; console.log((ok ? 'ok    ' : 'FAIL  ') + what); };
const FILE = 'build/tmp/rxmeter_ext.bin', AT = 0xA900 + 25;
mkdirSync('build/tmp', { recursive: true });

class Emu extends LineLink {
  constructor(ext) {
    super();
    this.p = spawn(PYTHON, ['emu/boot_chain.py', '--isa', ISA, '--serve', '--lcd', ...(ext ? ['--ext', ext] : [])], { stdio: ['pipe', 'pipe', 'inherit'] });
    createInterface({ input: this.p.stdout }).on('line', l => {
      if (l.startsWith('EXT WRITE OUTSIDE')) check(false, l);
      else if (l !== '.' && l[0] !== '#') this.gotText(l + '\n');
    });
  }
  async write(b) { this.p.stdin.write(new TextDecoder().decode(b).replace(/\r\n/, '\n') + '\n\n'); }
  cmd(c) { return super.cmd(c, 300000); }
  async state() { return (await this.cmd('state'))[0]; }
  async up() { return Number(/up_ms (\d+)/.exec(await this.state())[1]); }
  async idle(n) { for (let i = 0; i < n; i++) await this.cmd('ping'); }
  async wait(ms) { const t = await this.up(); while (await this.up() - t < ms) await this.idle(10); }
  async row(name) {
    for (const s of (await readConf(this)).sections) for (const x of await readSection(this, s.id)) if (x.name === name) return x;
  }
  async set(name, k) { return (await putSetting(this, (await this.row(name)).id, k)).value; }
  async rx(on) { this.p.stdin.write(`RX ${on}\n`); await this.wait(900); }
  // the row of side A's label: what stands at its right end
  async top() { const l = (await this.cmd('screen')).find(x => /^(0C|10)\|/i.test(x.replace(/^@/, ''))); return (l || '').split('|')[1]?.slice(14).trim() ?? 'no row'; }
  async save(f) { await this.wait(8000); this.p.stdin.write(`EXT ${f}\n`); await this.idle(5); }
  end() { this.p.stdin.write('QUIT\n'); this.p.kill(); }
}

let r = new Emu();
await r.cmd('ping');
let row = await r.row('RX METER');
check(row && row.value === 'BARS', 'BARS until chosen: ' + (row && row.value));
check((await readOptions(r, row)).join() === 'BARS,DBM', 'the choices');
await r.rx(1);
check((await r.state()).includes('rssi -70 carrier'), 'a signal: ' + await r.state());
check(await r.top() === '', 'BARS: no text there: "' + await r.top() + '"');
check(await r.set('RX METER', 1) === 'DBM', 'DBM chosen');
await r.wait(500);
check(await r.top() === '-70', 'the level: "' + await r.top() + '"');
await r.rx(0);
check(/^\d+S$/.test(await r.top()), 'the signal gone: how long ago: "' + await r.top() + '"');
await r.cmd('key EQ 4000');                          // = held: the monitor
await r.wait(2000);
check(await r.top() === '-130', 'the monitor open: the noise: "' + await r.top() + '"');
await r.wait(4000);
check(/^\d+S$/.test(await r.top()), 'closed again: "' + await r.top() + '"');
await r.save(FILE);
r.end();
let e = readFileSync(FILE);
check(e[AT] === 0x80 && e[AT + 1] === 0x56, 'saved beside SINGLE VFO: ' + e[AT]);

r = new Emu(FILE);
await r.cmd('ping');
check((await r.row('RX METER')).value === 'DBM', 'kept over power-off');
check((await r.row('WATCH MODE')).value !== 'SINGLE VFO', 'not SINGLE VFO');
await r.rx(1);
check(await r.top() === '-70', 'and shown: "' + await r.top() + '"');
check(await r.set('WATCH MODE', 0) === 'SINGLE VFO', 'SINGLE VFO chosen');
await r.save(FILE);
r.end();
e = readFileSync(FILE);
check(e[AT] === 0x81, 'both saved: ' + e[AT]);

e[AT] = 1;                                           // as 1.0.27 saved SINGLE VFO
writeFileSync(FILE, e);
r = new Emu(FILE);
await r.cmd('ping');
check((await r.row('WATCH MODE')).value === 'SINGLE VFO' && (await r.row('RX METER')).value === 'BARS', 'an older record: SINGLE VFO and BARS');
r.end();

e[AT] = 2;                                           // the SQ3A fork's MULTIWATCH VFO-B: nothing of ours
writeFileSync(FILE, e);
r = new Emu(FILE);
await r.cmd('ping');
check((await r.row('WATCH MODE')).value !== 'SINGLE VFO' && (await r.row('RX METER')).value === 'BARS', 'another fork\'s value: neither');
r.end();
console.log(bad ? `FAILED ${bad}` : 'ALL OK');
process.exit(bad ? 1 : 0);
