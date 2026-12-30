"""Browser Save Manager smoke test using only synthetic data and a fresh Chromium context."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import tempfile
import os
import threading
from playwright.sync_api import sync_playwright


class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()


def main():
    shell = Path(__file__).resolve().parents[2] / "web/shell"
    server = ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=shell))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/"
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=os.environ.get("CHROMIUM_PATH"))
            context = browser.new_context(accept_downloads=True)
            page = context.new_page()
            page.goto(url)
            page.evaluate("""async () => {
                const root = await navigator.storage.getDirectory();
                const saves = [{location:'install', name:'Campaign.h4s', file:new Blob(['abc']), size:3},
                  {location:'games', name:'Тест.H4S', file:new Blob(['1234']), size:4}];
                await H4Saves.restore(root, saves);
                const dirs = ['ReHoMM4','player','data','h4','install'];
                let dir = root;
                for (const name of dirs) dir = await dir.getDirectoryHandle(name);
                const unrelated = await dir.getFileHandle('unrelated.txt',{create:true});
                const out = await unrelated.createWritable(); await out.write('untouched'); await out.close();
            }""")
            page.locator("#save-manager summary").click()
            with page.expect_download() as downloaded:
                page.locator("#save-export").click()
            backup = Path(tmp) / "sample.h4backup"
            downloaded.value.save_as(backup)
            assert page.locator("#save-result").text_content() == "Backup prepared: 2 save(s). Keep the downloaded file."
            # Existing files: refuse the entire import, including case collisions.
            page.once("dialog", lambda d: d.accept())
            page.locator("#save-file").set_input_files(backup)
            page.wait_for_function("document.querySelector('#save-result').textContent.includes('already exists')")
            assert page.evaluate("""async () => {
                const entries=await H4Saves.scan(await navigator.storage.getDirectory());
                return entries.length===2 && await entries[0].file.text()==='abc';
            }""")
            # Verify same-origin session lock from a second page; no write while held.
            page.evaluate("""() => { navigator.locks.request('rehomm4-opfs-session',
                () => new Promise(resolve => { window.releaseTestLock=resolve; })); }""")
            page.wait_for_function("!!window.releaseTestLock")
            other = context.new_page()
            other.goto(url)
            other.locator("#save-manager summary").click()
            other.locator("#save-export").click()
            other.wait_for_function("document.querySelector('#save-result').textContent.includes('other ReHoMM4 tabs')")
            page.evaluate("window.releaseTestLock()")
            other.close()
            page.evaluate("""async () => {
                const root = await navigator.storage.getDirectory();
                await root.removeEntry('ReHoMM4',{recursive:true});
            }""")
            page.once("dialog", lambda d: d.accept())
            page.locator("#save-file").set_input_files(backup)
            page.wait_for_function("document.querySelector('#save-result').textContent==='Imported 2 save(s).'")
            assert page.evaluate("""async () => {
                const entries=await H4Saves.scan(await navigator.storage.getDirectory());
                return JSON.stringify(await Promise.all(entries.map(async e => [e.location,e.name,await e.file.text()])))
                    ===JSON.stringify([['install','Campaign.h4s','abc'],['games','Тест.H4S','1234']]);
            }""")
            # Malformed path and truncated data are rejected before creating any files.
            assert page.evaluate("""async () => {
                const make = (name,size,bytes) => {
                    const h=new TextEncoder().encode(JSON.stringify({format:'REHOMM4-SAVES-2',
                      files:[{name,location:'games',size}]}));
                    const n=new Uint8Array(4);new DataView(n.buffer).setUint32(0,h.length,true);
                    return new Blob([n,h,bytes]);
                };
                for (const bad of [make('../escape.h4s',3,'abc'),make('valid.h4s',4,'abc')]) {
                    try { await H4Saves.decode(bad); return false; } catch (_) {}
                }
                return true;
            }""")
            browser.close()
        print("PASS: real OPFS export/import roundtrip, collision, exclusive session lock, invalid archive")
    finally:
        server.shutdown()


if __name__ == "__main__":
    main()
