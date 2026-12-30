"""Cross-platform archive CLI and browser codec compatibility using temporary synthetic data."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("manager", ROOT / "tools/save_manager.py")
manager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(manager)


class Tests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.player = self.root / "player"
        self.player.mkdir()
        dirs = manager.save_dirs(self.player,True)
        (dirs["install"] / "Campaign.H4S").write_bytes(b"campaign")
        (dirs["games"] / "Тест.h4s").write_bytes(b"game")
        (dirs["games"] / "ignore.txt").write_bytes(b"ignore")
        self.archive = self.root / "exports.h4backup"

    def tearDown(self):
        self.temp.cleanup()

    def cli(self, player, action, archive, expected=0):
        proc = subprocess.run([sys.executable,str(ROOT/"tools/save_manager.py"),"--player-dir",str(player),
                               "--game-closed",action,str(archive)],capture_output=True,text=True)
        self.assertEqual(proc.returncode,expected,proc.stderr)

    def test_roundtrip_collision_and_corruption(self):
        self.cli(self.player,"export",self.archive)
        # Existing output is never overwritten.
        original = self.archive.read_bytes()
        self.cli(self.player,"export",self.archive,1)
        self.assertEqual(self.archive.read_bytes(),original)
        dest = self.root/"dest"
        dest.mkdir()
        self.cli(dest,"import",self.archive)
        dirs = manager.save_dirs(dest)
        self.assertEqual((dirs["install"]/"Campaign.H4S").read_bytes(),b"campaign")
        self.assertEqual((dirs["games"]/"Тест.h4s").read_bytes(),b"game")
        self.assertFalse((dirs["games"]/"ignore.txt").exists())
        self.cli(dest,"import",self.archive,1)
        corrupted = self.root/"corrupt.h4backup"
        corrupted.write_bytes(original[:-1] + bytes([original[-1] ^ 1]))
        clean = self.root/"clean"
        clean.mkdir()
        self.cli(clean,"import",corrupted,1)
        self.assertEqual(list(clean.iterdir()),[])

    def test_interoperability(self):
        self.cli(self.player,"export",self.archive)
        new_archive = self.root/"browser.h4backup"
        script = """
        const fs = require('node:fs');
        const S=require(process.argv[1]);
        (async()=>{
          const entries=await S.decode(new Blob([fs.readFileSync(process.argv[2])]));
          const contents=await Promise.all(entries.map(async e=>[e.name,await e.file.text()]));
          if(JSON.stringify(contents)!==JSON.stringify([['Campaign.H4S','campaign'],['Тест.h4s','game']])) process.exit(1);
          const again=await S.encode(entries);
          fs.writeFileSync(process.argv[3],Buffer.from(await again.arrayBuffer()));
        })().catch(e=>{console.error(e);process.exit(1)});
        """
        subprocess.run(["node","-e",script,str(ROOT/"web/shell/save_manager.js"),str(self.archive),str(new_archive)],check=True)
        entries,data=manager.read_archive(new_archive)
        self.assertEqual([e["name"] for e in entries],["Campaign.H4S","Тест.h4s"])
        self.assertEqual(data,[b"campaign",b"game"])

    def test_import_rollback(self):
        manager.export_archive(manager.save_dirs(self.player),self.archive)
        dest = self.root / "failed"
        dest.mkdir()
        original = manager.os.link
        def fail_second(temp, target):
            if target.name == "Тест.h4s":
                raise OSError("simulated write failure")
            original(temp,target)
        with patch.object(manager.os,"link",side_effect=fail_second):
            with self.assertRaises(OSError):
                manager.import_archive(dest,self.archive)
        dirs = manager.save_dirs(dest)
        self.assertEqual(list(dirs["games"].iterdir()),[])
        self.assertEqual([p for p in dirs["install"].iterdir() if p.is_file()],[])

    def test_unsafe_names(self):
        for name in ("../escape.h4s","C:evil.h4s","CON.h4s","a?.h4s","hidden/.x.h4s"):
            with self.subTest(name=name):
                self.assertFalse(manager.valid_name(name))


if __name__ == "__main__":
    unittest.main()
