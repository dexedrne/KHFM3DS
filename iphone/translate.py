"""Build Final Mix EE entry tables with the existing handheld decomp layouts."""
from pathlib import Path
import subprocess, sys
from collections import defaultdict
import build
from disc import ISOImage
from aot_maps import seed_ee_windows

def addresses(table):
    for line in table.read_text().splitlines():
        if line and line[0] == '0':
            yield int(line.split()[0], 16)

def translate(root, iso, stage, deps):
    with ISOImage(iso) as disc:
        serial, item = disc.boot()
        fingerprint = disc.fingerprint(item, 'sha256')
        if serial != 'SLPS-25198' or fingerprint not in (root/'tools/vita/discs.tsv').read_text().split():
            raise ValueError('Use a supported Final Mix image')
        elf = stage/'boot.elf'
        disc.extract_boot(item, elf)
    generated, overlays, modules, vu0, vu1 = (stage/n for n in ('Generated','Overlays','Modules','vu0','vu1'))
    for directory in (generated, overlays, modules, vu0, vu1):
        directory.mkdir(exist_ok=True)
    subprocess.run([sys.executable, '-I', root/'tools/shift/extract_kingdom.py', iso, '--overlays', '--out', stage/'files'], check=True)
    seeds = {f'{pc:x}' for pc in addresses(root/'layout.tsv')}
    for path in sorted((stage/'files').glob('*.x')):
        windows = defaultdict(list)
        for pc in addresses(root/'ovl'/path.stem/'layout.tsv'):
            windows[pc & ~65535].append(pc & 65535)
        data = path.read_bytes()
        # The EE loader reads words. Some overlays end in a partial word.
        seeds.update(seed_ee_windows(data + bytes(-len(data) % 4), dict(load=0xf20000, windows=windows.items()), overlays, path.name))
    if len(list((stage/'files').glob('*.x'))) != 12:
        raise ValueError('Missing Final Mix overlays')
    entries = stage/'entries.txt'
    entries.write_text(''.join(f'{pc}\n' for pc in sorted(seeds)))
    print(f'{serial}: {len(seeds)} entry points')
    build.translate(deps, elf, generated, entries, modules, overlays)
    return generated
