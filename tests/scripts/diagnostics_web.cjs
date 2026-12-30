const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '../../web/shell/index.html'), 'utf8');
const source = html.split('// BEGIN diagnostics summary (also run by the synthetic privacy test).')[1]
  .split('// END diagnostics summary')[0];
const context = vm.createContext({});
vm.runInContext(source, context);
const report = context.diagnosticsSummary([
  'h4: renderer GPU (auto)\nFATAL: /private/player/My Save.h4s access code example',
  'C0000005 account foo@bar.test',
  'CreateFile failed Illegal byte sequence /home/person',
  'invalid pthread_t outside secret'
], '0.5.8');
assert.match(report, /Renderer: GPU/);
assert.match(report, /fatal=1, access violation=1, thread=1, filename encoding=1/);
for (const sensitive of ['private', 'My Save', 'foo@bar', 'person', 'secret', 'outside'])
  assert(!report.includes(sensitive));
assert.match(context.diagnosticsSummary([], '0.5.8'), /no recognized markers/);
console.log('Browser diagnostics privacy test passed.');

// Exercise the actual page handlers with a minimal DOM/clipboard/download fixture.
const elements = new Map();
let download;
let copied;
let nextBlob;
const element = id => {
  if (!elements.has(id)) elements.set(id, {
    id, open: false, textContent: '', showModal() { this.open = true; },
    close() { this.open = false; }, addEventListener() {},
  });
  return elements.get(id);
};
Object.assign(context, {
  $: element, logLines: ['FATAL: /private/player/test.h4s access code example'],
  navigator: { clipboard: { async writeText(text) { copied = text; } } },
  Blob, URL: { createObjectURL(blob) { nextBlob = blob; return 'blob:fixture'; }, revokeObjectURL() {} },
  document: {
    body: { appendChild() {} },
    createElement() { return { click() { download = this.download; }, remove() {} }; },
  },
  setTimeout() {},
});
const handlers = html.split('// END diagnostics summary')[1].split("if (typeof BroadcastChannel === 'function')")[0];
vm.runInContext(handlers.replaceAll('@H4_VERSION@', '0.5.8'), context);
element('review-diagnostics').onclick();
assert(element('diagnostics-dialog').open);
const reviewed = element('diagnostics-preview').textContent;
assert.match(reviewed, /fatal=1/);
assert(!reviewed.includes('/private'));
// Any log updates after preview do not change the report sent or downloaded.
context.logLines.push('C0000005 foo@bar.test');
(async () => {
  await element('diagnostics-copy').onclick();
  assert.equal(copied, reviewed);
  element('diagnostics-download').onclick();
  assert.equal(download, 'rehomm4-diagnostics.txt');
  assert.equal(await nextBlob.text(), reviewed);
  element('diagnostics-close').onclick();
  assert(!element('diagnostics-dialog').open);
  console.log('Browser review, copy, download snapshot handlers passed.');
})().catch(err => { console.error(err); process.exitCode = 1; });
