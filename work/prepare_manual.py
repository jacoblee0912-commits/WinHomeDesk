"""Record an explicitly reviewed manual against the final executable."""
from pathlib import Path
import argparse
import datetime
import json
import subprocess
import pefile
from manual_package import MANUAL_FILES, sha256

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reviewed-on', required=True, type=datetime.date.fromisoformat)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parent.parent
    exe = repo / 'work/WinHomeDesk.exe'
    with pefile.PE(str(exe)) as pe:
        info = pe.VS_FIXEDFILEINFO[0]
        version = f'{info.FileVersionMS >> 16}.{info.FileVersionMS & 0xffff}.{info.FileVersionLS >> 16}-preview'
    manual = repo / 'manual-web'
    # Version text is part of the reviewed content, not silently rewritten here.
    for name in ('index.html', 'content.js', 'prompts.js'):
        if version not in (manual / 'dist' / name).read_text(encoding='utf-8'):
            raise ValueError(f'Update {name} for {version} before preparing the manual.')
    subprocess.run(['node', 'build-guide.cjs'], cwd=manual, check=True)
    subprocess.run(['node', 'validate.cjs'], cwd=manual, check=True)
    meta = dict(version=version, reviewed_on=args.reviewed_on.isoformat(),
                executable_sha256=sha256(exe),
                files={name: sha256(manual / 'dist' / name) for name in MANUAL_FILES})
    dest = repo / 'docs/manual-release.json'
    temp = dest.with_suffix('.json.tmp')
    temp.write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding='utf-8')
    temp.replace(dest)
    print('Reviewed manual recorded for ' + version)

if __name__ == '__main__':
    main()
