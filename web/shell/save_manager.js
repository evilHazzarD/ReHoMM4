/* Local-only browser save export/import. Called before WasmFS mounts OPFS. */
'use strict';
const H4Saves = (() => {
  const maxBytes = 128 * 1024 * 1024, maxFiles = 1000, maxHeader = 1024 * 1024;
  const magic = 'REHOMM4-SAVES-2';
  const lockName = 'rehomm4-opfs-session';
  const installPath = ['ReHoMM4', 'player', 'data', 'h4', 'install'];
  const reserved = /^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$/i;
  const validName = name => typeof name === 'string' && name.length <= 240 &&
    /^[^.][^/\\\x00-\x1f\x7f:]*\.h4s$/i.test(name) && !/[. ]$/.test(name) && !/[<>"|?*]/.test(name) && !reserved.test(name.split('.')[0]);
  const key = e => e.location + '/' + e.name.toLowerCase();
  async function directory(root, parts, create = false) {
    try {
      for (const part of parts) root = await root.getDirectoryHandle(part, { create });
      return root;
    } catch (e) {
      if (!create && e.name === 'NotFoundError') return null;
      throw e;
    }
  }
  async function folders(root, create = false) {
    const install = await directory(root, installPath, create);
    let games = null;
    if (install) {
      for await (const entry of install.values()) {
        if (entry.kind === 'directory' && entry.name.toLowerCase() === 'games') {
          if (games) throw new Error('More than one Games folder; cannot safely select one.');
          games = entry;
        }
      }
      if (!games && create) games = await install.getDirectoryHandle('games', { create: true });
    }
    return { install, games };
  }
  async function scan(root) {
    const dirs = await folders(root), result = [];
    let total = 0;
    for (const location of ['install', 'games']) {
      if (!dirs[location]) continue;
      for await (const entry of dirs[location].values()) {
        if (entry.kind !== 'file' || !/\.h4s$/i.test(entry.name)) continue;
        if (!validName(entry.name)) throw new Error('A save has a name that cannot be safely exported.');
        const file = await entry.getFile();
        total += file.size;
        if (result.length >= maxFiles || total > maxBytes) throw new Error('Too many saves or more than 128 MB.');
        result.push({ location, name: entry.name, size: file.size, file });
      }
    }
    return result;
  }
  async function digest(file) {
    return Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', await file.arrayBuffer())),
      b => b.toString(16).padStart(2, '0')).join('');
  }
  async function encode(entries) {
    validate(entries);
    const metadata = [];
    for (const { location, name, size, file } of entries) {
      if (file.size !== size) throw new Error('Invalid save length.');
      metadata.push({ location, name, size, sha256: await digest(file) });
    }
    const header = new TextEncoder().encode(JSON.stringify({ format: magic, files: metadata }));
    if (header.length > maxHeader) throw new Error('Backup header exceeds limit.');
    const length = new Uint8Array(4);
    new DataView(length.buffer).setUint32(0, header.length, true);
    return new Blob([length, header, ...entries.map(e => e.file)], { type: 'application/octet-stream' });
  }
  function validate(entries) {
    if (!Array.isArray(entries) || entries.length > maxFiles) throw new Error('Invalid save list.');
    let total = 0;
    const names = new Set();
    for (const e of entries) {
      if (!e || !['install', 'games'].includes(e.location) || !validName(e.name) ||
          !Number.isSafeInteger(e.size) || e.size < 0 || names.has(key(e)))
        throw new Error('Invalid or duplicate save entry.');
      names.add(key(e));
      total += e.size;
      if (total > maxBytes) throw new Error('Backup exceeds 128 MB.');
    }
    return total;
  }
  async function decode(blob) {
    if (blob.size < 4 || blob.size > maxBytes + maxHeader + 4) throw new Error('Invalid backup size.');
    const len = new DataView(await blob.slice(0, 4).arrayBuffer()).getUint32(0, true);
    if (!len || len > maxHeader || len + 4 > blob.size) throw new Error('Invalid backup header.');
    const header = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(await blob.slice(4, 4 + len).arrayBuffer()));
    if (header?.format !== magic || validate(header.files) + 4 + len !== blob.size)
      throw new Error('Invalid or incomplete backup.');
    let offset = 4 + len;
    const decoded = [];
    for (const e of header.files) {
      const file = blob.slice(offset, offset + e.size);
      offset += e.size;
      if (typeof e.sha256 !== 'string' || await digest(file) !== e.sha256)
        throw new Error('Backup checksum mismatch.');
      decoded.push({ location: e.location, name: e.name, size: e.size, file });
    }
    return decoded;
  }
  async function restore(root, entries) {
    validate(entries);
    if (!entries.length) return 0;
    if (entries.some(e => e.file.size !== e.size)) throw new Error('Invalid save length.');
    const dirs = await folders(root, true);
    // Preflight case-insensitive collisions including non-save files/directories. Never replace.
    for (const location of ['install', 'games']) {
      const names = new Set();
      for await (const name of dirs[location].keys()) names.add(name.toLowerCase());
      if (entries.some(e => e.location === location && names.has(e.name.toLowerCase())))
        throw new Error('A save name already exists. Move or rename the existing save first.');
    }
    const created = [];
    try {
      for (const e of entries) {
        const dir = dirs[e.location];
        const handle = await dir.getFileHandle(e.name, { create: true });
        created.push([dir, e.name]);
        const writer = await handle.createWritable();
        try { await writer.write(e.file); await writer.close(); }
        catch (err) { try { await writer.abort(); } catch (_) {} throw err; }
      }
    } catch (err) {
      // Only remove files we created, while holding the same exclusive session lock.
      let failed = false;
      for (const [dir, name] of created.reverse()) {
        try { await dir.removeEntry(name); } catch (_) { failed = true; }
      }
      throw new Error(String(err.message || err) + (failed ? ' Some new files could not be cleaned up.' : ' No saves imported.'));
    }
    return created.length;
  }
  async function exclusive(run) {
    if (!navigator.locks || !navigator.storage?.getDirectory)
      throw new Error('This browser does not support safe save management.');
    return navigator.locks.request(lockName, { ifAvailable: true }, lock => {
      if (!lock) throw new Error('Close the running game or other ReHoMM4 tabs first.');
      return run();
    });
  }
  return { scan, encode, decode, restore, exclusive };
})();
if (typeof module !== 'undefined') module.exports = H4Saves;
