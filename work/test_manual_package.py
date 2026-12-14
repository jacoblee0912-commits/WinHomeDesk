from pathlib import Path
import json
import tempfile
import unittest
from manual_package import MANUAL_FILES, sha256, verify_manual, include_manual

class ManualReleaseTests(unittest.TestCase):
    def test_payload_and_stale_review_rejection(self):
        with tempfile.TemporaryDirectory() as temp:
            repo=Path(temp);dist=repo/'manual-web/dist';dist.mkdir(parents=True)
            (repo/'docs').mkdir();exe=repo/'WinHomeDesk.exe';exe.write_bytes(b'build-A')
            for name in MANUAL_FILES:(dist/name).write_text('fixture '+name,encoding='utf-8')
            meta=dict(version='0.4.6-preview',executable_sha256=sha256(exe),files={n:sha256(dist/n) for n in MANUAL_FILES})
            record=repo/'docs/manual-release.json'
            with self.assertRaises(ValueError):verify_manual(repo,meta['version'],exe)
            record.write_text(json.dumps(meta),encoding='utf-8')
            verified=verify_manual(repo,meta['version'],exe)
            stage=repo/'package';stage.mkdir();include_manual(repo,stage,verified)
            self.assertIn('Manual/index.html',(stage/'Manual.html').read_text(encoding='utf-8'))
            for name in MANUAL_FILES:self.assertEqual(sha256(stage/'Manual'/name),meta['files'][name])
            with self.assertRaises(ValueError):verify_manual(repo,'0.4.7-preview',exe)
            exe.write_bytes(b'build-B')
            with self.assertRaises(ValueError):verify_manual(repo,meta['version'],exe)
            exe.write_bytes(b'build-A');(dist/'content.js').write_text('unreviewed edit')
            with self.assertRaises(ValueError):verify_manual(repo,meta['version'],exe)
            (dist/'content.js').write_text('fixture content.js');(dist/'prompts.js').unlink()
            with self.assertRaises(ValueError):verify_manual(repo,meta['version'],exe)

if __name__=='__main__':unittest.main()
