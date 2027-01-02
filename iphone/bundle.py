"""Package one private, unsigned iPhone app for the selected disc."""
import plistlib, zipfile, shutil
from pathlib import Path
import build
from disc import ISOImage

def bundle(root, deps, exe):
    name = 'KHSMC'
    with ISOImage(root/'kh1.iso') as disc:
        serial, boot = disc.boot()
        profile = dict(title=name,
                       bundleID='com.dexedrne.SoraMayCry', serial=serial, bootSHA256=disc.fingerprint(boot,'sha256'))
    out = root/name
    (out/'Payload').mkdir()
    app = out/'Payload'/(name+'.app')
    build.app_bundle(deps,exe,app,profile)
    info = build.bundle_info(profile)
    info.update(CFBundleVersion='8',CFBundleShortVersionString='0.1.7',PS2AppleCheckEEWindows=True)
    for key in ('UISupportedInterfaceOrientations','UISupportedInterfaceOrientations~ipad'):
        info[key] = [*info[key], 'UIInterfaceOrientationPortrait', 'UIInterfaceOrientationPortraitUpsideDown']
    info.update(plistlib.loads((out/'icon.plist').read_bytes()))
    (app/'Info.plist').write_bytes(plistlib.dumps(info))
    blank=root/'blank.ps2'
    if blank.stat().st_size!=8650752 or not blank.read_bytes().startswith(b'Sony PS2 Memory Card Format '):
        raise ValueError('Expected an empty formatted 8 MB PS2 card')
    shutil.copyfile(blank,app/'Blank.ps2')
    shutil.copyfile(root/'kh/iphone/Beach.jpg',app/'Beach.jpg')
    if (root/'Coat.bin').is_file():
        shutil.copyfile(root/'Coat.bin',app/'Coat.bin')
    for icon in (out/'icons').iterdir():
        shutil.copy2(icon,app)
    shutil.copy2(out/'icons'/'AppIcon60x60@2x.png',app/'PS2AppleIcon.png')
    for path in (root/'ps'/'LICENSE',root/'ps'/'licenses'/'GPL-3.0.txt',root/'kh'/'LICENSE'):
        shutil.copy2(path,app/'Licenses'/(path.parent.name+'-'+path.name))
    with zipfile.ZipFile(out/(name+'.ipa'),'w',zipfile.ZIP_DEFLATED) as archive:
        for path in app.rglob('*'):
            if path.is_file():
                archive.write(path,path.relative_to(out))

if __name__=='__main__':
    root=Path.cwd()
    bundle(root,build.prepare(root/'cache'),root/'stage/iPhoneOS/PS2Game.app/PS2Game')
