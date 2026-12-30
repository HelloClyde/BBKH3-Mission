"""Verify the HD02 resource input and package the BUA built in this job."""
import argparse
import hashlib
from pathlib import Path
import shutil
import zipfile

ROOT = Path(__file__).resolve().parent
ARCHIVE = ROOT / 'build/HD02-inputs.zip'
ASSETS = {
    'Mission/MISSION.HD': '3f6234e3219724581ed426829a581c2fc32335304e2890c7d6fcb3e814151287',
    'OFL.txt': '6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2',
    'icon.png': 'edf79a662c25e22f3ad77a7f34d733ded872227ce7a3c16e14d2c565808741f1',
}


def checksum(stream):
    return hashlib.file_digest(stream, 'sha256').hexdigest()


def digest(path):
    with path.open('rb') as stream:
        return checksum(stream)


def extract():
    if digest(ARCHIVE) != '56cafa160cf5c7c478ca53d36c47faa29c92e3cbf42b77b7575028555914c85c':
        raise ValueError('HD02 archive checksum mismatch')
    with zipfile.ZipFile(ARCHIVE) as z:
        for name, expected in ASSETS.items():
            dest = ROOT / ('inputs' if name == 'icon.png' else 'dist') / name
            if dest.exists() and digest(dest) != expected:
                raise ValueError(f'Preserve existing {dest} before extracting')
            dest.parent.mkdir(parents=True, exist_ok=True)
            with z.open(name) as src, dest.open('wb') as out:
                shutil.copyfileobj(src, out)
            if digest(dest) != expected:
                raise ValueError(name)


def package():
    folder = ROOT / 'build/release'
    folder.mkdir(parents=True, exist_ok=True)
    standalone = folder / 'BBKH3-Mission.bua'
    shutil.copyfile(ROOT / 'dist/使命.bua', standalone)
    bundle = folder / 'BBKH3-Mission-full.zip'
    files = {'使命.bua': standalone, 'Mission/MISSION.HD': ROOT / 'dist/Mission/MISSION.HD',
             'OFL.txt': ROOT / 'dist/OFL.txt', '使用说明.txt': ROOT / 'docs/install.txt'}
    hashes = {k: digest(v) for k, v in files.items()}
    for name in ['Mission/MISSION.HD', 'OFL.txt']:
        if hashes[name] != ASSETS[name]:
            raise ValueError(name)
    with zipfile.ZipFile(bundle, 'w', zipfile.ZIP_DEFLATED, compresslevel=3) as z:
        for name, path in files.items():
            z.write(path, name)
        z.writestr('SHA256.txt', ''.join(f'{v}  {k}\n' for k, v in hashes.items()))
    with zipfile.ZipFile(bundle) as z:
        for name, expected in hashes.items():
            with z.open(name) as f:
                if checksum(f) != expected:
                    raise ValueError(name)
    (folder / 'SHA256SUMS.txt').write_text(
        ''.join(f'{digest(p)}  {p.name}\n' for p in (standalone, bundle)), 'utf8', newline='\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--extract', action='store_true')
    extract() if parser.parse_args().extract else package()
