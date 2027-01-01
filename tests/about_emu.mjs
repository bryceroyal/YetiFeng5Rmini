// What the menu and MENU -> ABOUT show as the version, and that it fits the screen (128 pixels, 6 a letter).
//   node tests/about_emu.mjs [DIR]      a build with make YETI=22 or YETI=270101 shows the official version and the Yeti name
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { LineLink } from '../web/lib/remote.js';
import { PYTHON, ISA } from './python.mjs';

const DIR = process.argv[2] || 'build/fw';
let bad = 0;
const check = (ok, what) => { bad += !ok; console.log((ok ? 'ok    ' : 'FAIL  ') + what); };

class Emu extends LineLink {
  constructor() {
    super();
    this.text = [];
    this.p = spawn(PYTHON, ['emu/boot_chain.py', '--dir', DIR, '--isa', ISA, '--serve', '--calib', '--texts'], { stdio: ['pipe', 'pipe', 'inherit'] });
    createInterface({ input: this.p.stdout }).on('line', l => {
      if (l.startsWith('#text ')) this.text.push(l.slice(6));
      if (l !== '.' && l[0] !== '#') this.gotText(l + '\n');
    });
  }
  async write(b) { this.p.stdin.write(new TextDecoder().decode(b).replace(/\r\n/, '\n') + '\n\n'); }
  cmd(c) { return super.cmd(c, 60000); }
  async up() { return Number(/up_ms (\d+)/.exec((await this.cmd('state'))[0])[1]); }
  async key(k) { this.text = []; await this.cmd(`key ${k} 70`); const t = await this.up(); while (await this.up() - t < 300) for (let i = 0; i < 15; i++) await this.cmd('ping'); }
}
const r = new Emu();
await r.cmd('ping');
await r.key('MENU');
await r.key('UP');
console.log('menu  ', r.text.filter(l => /Yeti|\d\.\d|ABOUT/.test(l)).join(' | '));
await r.key('MENU');
const t = r.text.map(l => { const [y, x, ...s] = l.split(' '); return { x: +x, y: +y, s: s.join(' ') }; });
for (const l of t) console.log('about ', l.y, l.x, l.s);
const at = y => t.find(l => l.y === y && l.x === 58)?.s || '';
if (/^Yeti/.test(at(52))) {
  check(/^\d+\.\d+\.\d+[a-z]?$/.test(at(38)), 'VERSION is the official one: ' + at(38));
  check(/^Yeti(\d{2}|\d{6})$/.test(at(52)), 'BUILD is the Yeti name alone: ' + at(52));
  for (const y of [38, 52]) check(58 + 6 * at(y).length <= 128, `${at(y)} fits`);
} else
  check(at(38) && at(52), `no Yeti name: VERSION ${at(38)}, BUILD ${at(52)}`);
await r.key('1');
const info = l => (r.text.map(x => x.split(' ')).filter(x => x[1] === '56').map(x => x.slice(2).join(' ').trim())).includes(l);
check(info(at(38)) && (info(at(52)) || !/^Yeti/.test(at(52))), 'SYSTEM INFO says the same');
r.p.kill();
console.log(bad ? `${bad} FAILED` : 'about_emu: all passed');
process.exit(bad ? 1 : 0);
