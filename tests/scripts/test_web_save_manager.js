/* Dependency-free synthetic OPFS test: node tests/scripts/test_web_save_manager.js */
const assert = require('node:assert/strict');
const S = require('../../web/shell/save_manager.js');

class Dir {
  kind = 'directory';
  children = new Map();
  constructor(name = '') { this.name = name; }
  async *keys() { yield* this.children.keys(); }
  async *values() { yield* this.children.values(); }
  async getDirectoryHandle(name, {create = false} = {}) {
    return this.lookup(name, create, () => new Dir(name), 'directory');
  }
  async getFileHandle(name, {create = false} = {}) {
    return this.lookup(name, create, () => new FileHandle(name), 'file');
  }
  lookup(name, create, factory, kind) {
    if (!this.children.has(name)) {
      if (!create) throw new DOMException('missing','NotFoundError');
      this.children.set(name, factory());
    }
    const value = this.children.get(name);
    if (value.kind !== kind) throw new DOMException('wrong type', 'TypeMismatchError');
    return value;
  }
  async removeEntry(name) { this.children.delete(name); }
}
class FileHandle {
  kind = 'file';
  constructor(name) { this.name = name; this.blob = new Blob(); }
  async getFile() { return this.blob; }
  async createWritable() {
    let pending;
    return {
      write: async blob => {
        if (this.name === 'fail.h4s') throw Error('simulated IO failure');
        pending = blob;
      },
      close: async () => { this.blob = pending; },
      abort: async () => {},
    };
  }
}
function entry(location, name, data) {
  const file = new Blob([data]);
  return {location, name, size:file.size, file};
}
function malformed(files, content) {
  const header = new TextEncoder().encode(JSON.stringify({format:'REHOMM4-SAVES-2',files}));
  const prefix = new Uint8Array(4);
  new DataView(prefix.buffer).setUint32(0, header.length, true);
  return new Blob([prefix,header,content]);
}
(async () => {
  const root = new Dir();
  assert.deepEqual(await S.scan(root), []);
  const entries = [entry('games','Тест.H4S','game'),entry('install','Campaign.h4s','campaign')];
  assert.equal(await S.restore(root, entries), 2);
  const files = await S.scan(root);
  const backup = await S.encode(files), decoded = await S.decode(backup);
  assert.deepEqual(await Promise.all(decoded.map(async x=>[x.name, await x.file.text()])),
    [['Campaign.h4s','campaign'],['Тест.H4S','game']]);
  const bytes = new Uint8Array(await backup.arrayBuffer());
  bytes[bytes.length - 1] ^= 1;
  await assert.rejects(S.decode(new Blob([bytes])), /checksum mismatch/);
  const fresh = new Dir();
  assert.equal(await S.restore(fresh,decoded),2);
  assert.equal(await S.scan(fresh).then(x=>x.length),2);
  await assert.rejects(S.restore(fresh,[entry('games','тест.h4s','other'),entry('games','new.h4s','new')]), /already exists/);
  assert.equal((await S.scan(fresh)).length, 2);
  await assert.rejects(S.restore(fresh,[entry('games','new.h4s','new'),entry('games','fail.h4s','fail')]), /No saves imported/);
  assert.equal((await S.scan(fresh)).length, 2);
  await assert.rejects(S.decode(malformed([{name:'../bad.h4s',location:'games',size:3}],'bad')),/Invalid/);
  await assert.rejects(S.decode(malformed([{name:'bad.h4s',location:'../outside',size:3}],'bad')),/Invalid/);
  await assert.rejects(S.decode(malformed([{name:'valid.h4s',location:'games',size:4}],'bad')),/incomplete/);
  await assert.rejects(S.decode(malformed([{name:'X.h4s',location:'games',size:1},{name:'x.h4s',location:'games',size:1}],'ab')),/duplicate/);
  await assert.rejects(S.decode(malformed([{name:'bad.h4s',location:'games',size:128*1024*1024+1}],'')),/exceeds/);
  Object.defineProperty(globalThis,'navigator',{value:{storage:{getDirectory:()=>root},locks:{request:(_n,_o,cb)=>cb(null)}}});
  await assert.rejects(S.exclusive(()=>{throw Error('must not run');}),/Close the running game/);
  console.log('PASS synthetic OPFS roundtrip, case collision, rollback, unsafe archive and lock refusal');
})().catch(err=>{console.error(err);process.exitCode=1;});
