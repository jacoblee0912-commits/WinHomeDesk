"""Required offline manual payload and release review checks."""
from pathlib import Path
import hashlib
import json
import shutil

MANUAL_FILES = ('index.html', 'style.css', 'app.js', 'content.js', 'prompts.js',
                'icon.svg', 'AI_AGENT_GUIDE.md')

def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def verify_manual(repo, version, executable):
    repo = Path(repo)
    record = repo / 'docs/manual-release.json'
    if not record.is_file():
        raise ValueError('Manual review missing. Update the manual, then run work/prepare_manual.py.')
    meta = json.loads(record.read_text(encoding='utf-8'))
    if meta.get('version') != version:
        raise ValueError('Manual version does not match the executable. Review the updated manual first.')
    if meta.get('executable_sha256') != sha256(executable):
        raise ValueError('Executable changed since manual review. Review the manual for this build.')
    if set(meta.get('files', {})) != set(MANUAL_FILES):
        raise ValueError('Manual payload manifest is incomplete.')
    for name in MANUAL_FILES:
        path = repo / 'manual-web/dist' / name
        if not path.is_file() or sha256(path) != meta['files'][name]:
            raise ValueError('Manual file missing or changed after review: ' + name)
    return meta

def include_manual(repo, stage, meta):
    repo, stage = Path(repo), Path(stage)
    target = stage / 'Manual'
    target.mkdir()
    for name in MANUAL_FILES:
        shutil.copy2(repo / 'manual-web/dist' / name, target / name)
    (target / 'release.json').write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding='utf-8')
    (stage / 'Manual.html').write_text('''<!doctype html>
<html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="refresh" content="0;url=Manual/index.html"><title>WinHomeDesk 사용 설명서 / Manual</title>
<h1>WinHomeDesk 사용 설명서 / Manual</h1><p><a href="Manual/index.html">매뉴얼 열기 / Open manual</a></p>
<p>목차 · 검색 · 자가 진단 · 외부망 설정 · AI 개발 프롬프트</p>
<p><a href="Manual/AI_AGENT_GUIDE.md">AI 전달용 문서 / Guide for AI agents</a></p></html>''', encoding='utf-8')
