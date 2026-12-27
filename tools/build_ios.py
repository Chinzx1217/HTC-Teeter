import ctypes, hashlib, json, os, plistlib, re, shutil, struct, subprocess, sys, zipfile
from pathlib import Path
SRC = Path(__file__).resolve().parents[1]
TOP = SRC / 'dist'
TOP.mkdir(exist_ok=True)
B = SRC / 'build' / 'ios'
LLVM = Path(r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin')
LD = r'E:\Tools\xnu-win\ldbin\ld.exe'
LLD = r'E:\Download\Ai Project\iPad Workspace\_tools\lld\ld64.lld.exe'
SDK32, SDK64 = r'E:\Tools\ios-sdk\iPhoneOS9.3.sdk', r'E:\Tools\ios-sdk\iPhoneOS12.4.sdk'
IDENT, NAME, VERSION = 'org.chinzx.teeter', 'HTC Teeter', '1.0'
MIN32, MIN64 = '6.0', '7.0'
FRAMEWORKS = ['UIKit', 'Foundation', 'CoreFoundation', 'CoreGraphics']
SOURCES = ['ios/main.m']
k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
k.SetProcessAffinityMask(ctypes.c_void_p(k.GetCurrentProcess()), ctypes.c_size_t(4))
ENV = dict(os.environ, PATH=r'E:\Tools\msys64\usr\bin' + os.pathsep + os.environ['PATH'])


def run(*a, cwd=SRC):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, errors='replace', cwd=cwd, env=ENV)
    t = [l for l in (r.stdout + r.stderr).splitlines() if l.strip() and 'directory not found for option' not in l]
    if t and r.returncode: print('\n'.join(t[:60]))
    elif t and 'nm' not in str(a[0]): print('\n'.join(t[:30]))
    if r.returncode: sys.exit('FAILED ' + os.path.basename(str(a[0])))
    return r.stdout


def compile_all(arch, mini, sdk):
    out = []
    for s in SOURCES:
        o = B / (arch + '-' + Path(s).stem + '.o')
        run(LLVM / 'clang.exe', '-target', '%s-apple-ios%s' % (arch, mini), '-isysroot', sdk, '-O2', '-Wall', '-Wextra', '-ffp-contract=off', '-fno-stack-protector',
            *(['-fno-objc-arc', '-fobjc-exceptions', '-fblocks'] if s.endswith('.m') else []), '-DGLES_SILENCE_DEPRECATION=1', '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness',
            '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-unguarded-availability-new', '-Wno-objc-method-access', '-Wno-undeclared-selector',
            '-ffile-prefix-map=%s=.' % SRC, '-c', s, '-o', o)
        out.append(o)
    return out


def adhoc(raw):
    """a plain ad hoc signature (SHA-1, as iOS 6 knows it) for the armv7 half; Impactor and the like put their own in its place"""
    n, size = struct.unpack_from('<2I', raw, 16)
    assert not any(raw[28 + size:44 + size]), 'no room for one more load command'
    raw += bytes(-len(raw) % 16)
    off, ident = len(raw), IDENT.encode() + b'\0'
    pages, hashes = (off + 4095) // 4096, 44 + len(ident)
    cdlen = hashes + 20 * pages
    total = 28 + cdlen + 8
    room = (total + 15) & ~15
    struct.pack_into('<4I', raw, 28 + size, 0x1D, 16, off, room)
    struct.pack_into('<2I', raw, 16, n + 1, size + 16)
    at = 28
    for _ in range(n):
        cmd, step = struct.unpack_from('<2I', raw, at)
        if cmd == 1 and raw[at + 8:at + 24].rstrip(b'\0') == b'__LINKEDIT':
            start = struct.unpack_from('<I', raw, at + 32)[0]
            struct.pack_into('<I', raw, at + 36, off + room - start)
            struct.pack_into('<I', raw, at + 28, (off + room - start + 4095) & ~4095)
        at += step
    cd = struct.pack('>9I4BI', 0xFADE0C02, cdlen, 0x20001, 2, hashes, 44, 0, pages, off, 20, 1, 0, 12, 0) + ident
    cd += b''.join(hashlib.sha1(raw[i:min(i + 4096, off)]).digest() for i in range(0, off, 4096))
    assert len(cd) == cdlen
    blob = struct.pack('>7I', 0xFADE0CC0, total, 2, 0, 28, 0x10000, 28 + cdlen) + cd + struct.pack('>2I', 0xFADE0B01, 8)
    return bytes(raw) + blob.ljust(room, b'\0')


def legacy_cpu(arch, minimum):
    obj = compile_all(arch, minimum, SDK32)
    exports = json.loads((SRC / 'tools/ios-imports.json').read_text())
    libs = sorted(set(exports.values()))
    und, dfn = set(), set()
    for o in obj:
        for l in run(LLVM / 'llvm-nm.exe', '-g', o).splitlines():
            p = l.split()
            if len(p) == 2 and p[0] == 'U': und.add(p[1])
            elif len(p) == 3: dfn.add(p[2])
    want = und - dfn
    if arch == 'armv6': want.add('_exit')
    missing = sorted(want - set(exports))
    assert not missing, ('not in iOS 6', missing)
    per = {}
    for s in want | {'dyld_stub_binder'}: per.setdefault(exports[s], set()).add(s)
    stubs = []
    for lib in libs:
        if lib not in per: continue
        n = lib.rsplit('/', 1)[1]
        a, o, d = B / (n + '.s'), B / (n + '.o'), B / (n + '.dylib')
        a.write_text('.text\n.align 2\n' + ''.join('.globl %s\n%s:\n' % (s, s) for s in sorted(per[lib])) + '.long 0\n', newline='\n')
        run(LLVM / 'clang.exe', '-target', arch + '-apple-ios' + minimum, '-c', a, '-o', o)
        run(LD, '-arch', arch, '-dylib', '-ios_version_min', '6.0', '-install_name', lib, '-current_version', '1.0.0', '-compatibility_version', '1.0.0', '-o', d, o)
        stubs.append(d)
    un = B / arch
    run(LD, '-arch', arch, '-ios_version_min', minimum, *(['-pie'] if arch == 'armv7' else []), '-dead_strip', '-x', '-e', 'start' if arch == 'armv6' else '_main', *([Path(os.environ.get('IOS_LEGACY_CRT', SRC / 'build/crt1.o'))] if arch == 'armv6' else []), '-headerpad', '0x400', '-o', un, *obj, *stubs)
    raw = bytearray(un.read_bytes())
    at = 28
    for _ in range(struct.unpack_from('<I', raw, 16)[0]):
        cmd, size = struct.unpack_from('<II', raw, at)
        if cmd == 0x25: struct.pack_into('<I', raw, at + 12, 0x90300)                 # LC_VERSION_MIN_IPHONEOS: SDK 9.3
        at += size
    data = adhoc(raw)
    print(arch, len(want), 'imports matched')
    return data


def arm64():
    obj = compile_all('arm64', MIN64, SDK64)
    out = B / IDENT                                                                   # the linker takes this name for the signature
    a = [LLD, '-arch', 'arm64', '-platform_version', 'ios', MIN64, '12.4', '-syslibroot', SDK64, '-pie', '-dead_strip', '-x', '-adhoc_codesign', '-headerpad', '0x400', '-o', IDENT, *obj]
    for f in FRAMEWORKS: a += ['-framework', f]
    run(*a, '-lz', '-lobjc', '-lSystem', cwd=B)
    return out.read_bytes()


def fat(parts):
    off, head, body, at = 0x4000, struct.pack('>II', 0xCAFEBABE, len(parts)), b'', 0x4000
    for cpu, sub, d in parts:
        head += struct.pack('>5I', cpu, sub, at, len(d), 14)
        pad = -len(d) % 0x4000
        body += d + b'\0' * pad
        at += len(d) + pad
    return head.ljust(off, b'\0') + body


def launch_images(app):
    """black, one per screen the 12.4 SDK's iOS versions look for; without them iPhones show the app in a smaller frame"""
    from PIL import Image
    entries = []
    for w, h, scales, ver in ((320, 480, (1, 2), '6.0'), (320, 568, (2,), '6.0'), (375, 667, (2,), '8.0'), (414, 736, (3,), '8.0'), (375, 812, (3,), '11.0'), (414, 896, (2, 3), '12.0'),
                              (390, 844, (3,), '14.0'), (393, 852, (3,), '16.0'), (402, 874, (3,), '18.0'), (420, 912, (3,), '26.0'), (428, 926, (3,), '14.0'), (430, 932, (3,), '16.0'), (440, 956, (3,), '18.0')):
        n = 'Default' if h == 480 else 'Default-%dh' % h
        for s in scales:
            for land in (0, 1):
                if h < 660 and land: continue                                          # up to the 5: portrait pictures only
                Image.new('P', (h * s, w * s) if land else (w * s, h * s), 0).save(app / ('%s%s%s.png' % (n, '-Landscape' if land else '', '' if s == 1 else '@%dx' % s)), optimize=True)
        entries.append(dict(UILaunchImageMinimumOSVersion='7.0' if ver == '6.0' else ver, UILaunchImageName=n, UILaunchImageOrientation='Portrait', UILaunchImageSize='{%d, %d}' % (w, h)))
        if h > 660: entries.append(dict(UILaunchImageMinimumOSVersion=ver, UILaunchImageName=n + '-Landscape', UILaunchImageOrientation='Landscape', UILaunchImageSize='{%d, %d}' % (w, h)))
    pads = []
    for s in (1, 2):
        Image.new('P', (1024 * s, 768 * s), 0).save(app / ('Default-Landscape%s~ipad.png' % ('' if s == 1 else '@2x')), optimize=True)
    for o in ('Portrait', 'Landscape'):
        pads.append(dict(UILaunchImageMinimumOSVersion='7.0', UILaunchImageName='Default-Landscape', UILaunchImageOrientation=o, UILaunchImageSize='{768, 1024}'))
    return entries, pads


def main(legacy=False):
    if B.exists(): shutil.rmtree(B)                                                    # only this script's own output folder
    app = B / 'Payload' / (NAME + '.app')
    app.mkdir(parents=True)
    exe = legacy_cpu('armv6', '2.0') if legacy else fat([(12, 9, legacy_cpu('armv7', MIN32)), (0x100000C, 0, arm64())])
    (app / NAME).write_bytes(exe)
    shutil.copyfile(SRC / 'game.html', app / 'game.html')
    icons = sorted((SRC / 'build/ios-icons').glob('*.png'))
    assert len(icons) == 17, 'run tools/icons.py (build_android.py does)'
    for i in icons: shutil.copyfile(i, app / i.name)
    phone, pad = launch_images(app)
    I = lambda *n: dict(CFBundlePrimaryIcon=dict(CFBundleIconFiles=list(n), UIPrerenderedIcon=True))
    land = ['UIInterfaceOrientationPortrait', 'UIInterfaceOrientationLandscapeRight', 'UIInterfaceOrientationLandscapeLeft']
    info = {'CFBundleName': NAME, 'CFBundleDisplayName': NAME, 'CFBundleIdentifier': IDENT, 'CFBundleExecutable': NAME, 'CFBundlePackageType': 'APPL', 'CFBundleSignature': '????',
            'CFBundleVersion': '1', 'CFBundleShortVersionString': VERSION, 'CFBundleInfoDictionaryVersion': '6.0', 'CFBundleDevelopmentRegion': 'en',
            'CFBundleLocalizations': ['en'], 'CFBundleSupportedPlatforms': ['iPhoneOS'], 'DTPlatformName': 'iphoneos', 'MinimumOSVersion': '2.0' if legacy else MIN32,
            'LSRequiresIPhoneOS': True, 'UIDeviceFamily': [1, 2], 'UIRequiredDeviceCapabilities': [] if legacy else ['armv7'], 'UIStatusBarHidden': True, 'UIPrerenderedIcon': True,
            'UIViewControllerBasedStatusBarAppearance': True, 'UIRequiresFullScreen': True, 'UIInterfaceOrientation': land[0],
            'UISupportedInterfaceOrientations': land, 'UISupportedInterfaceOrientations~ipad': land, 'CADisableMinimumFrameDurationOnPhone': True,
            'CFBundleIconFile': 'Icon.png', 'CFBundleIconFiles': [i.name for i in icons],
            'CFBundleIcons': I('Icon.png', 'Icon@2x.png', 'Icon-60@2x.png', 'Icon-60@3x.png', 'Icon-Small.png', 'Icon-Small@2x.png', 'Icon-Small@3x.png', 'Icon-Small-40@2x.png', 'Icon-Small-40@3x.png'),
            'CFBundleIcons~ipad': I('Icon-72.png', 'Icon-72@2x.png', 'Icon-76.png', 'Icon-76@2x.png', 'Icon-83.5@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png', 'Icon-Small-40.png',
                                    'Icon-Small-40@2x.png', 'Icon-Small-50.png', 'Icon-Small-50@2x.png'),
            'UILaunchImages': phone, 'UILaunchImages~ipad': pad, 'UILaunchScreen': {}, 'NSMotionUsageDescription': 'Teeter'}
    (app / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
    (app / 'PkgInfo').write_bytes(b'APPL????')
    ipa = TOP / ('HTC-Teeter-%s-%s.ipa' % (VERSION, 'armv6-legacy' if legacy else 'universal'))
    with zipfile.ZipFile(ipa, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for d in ('Payload/', 'Payload/%s.app/' % NAME):
            i = zipfile.ZipInfo(d); i.create_system = 3; i.external_attr = 0o40755 << 16 | 0x10; z.writestr(i, b'')
        for f in sorted(app.iterdir()):
            i = zipfile.ZipInfo('Payload/%s.app/%s' % (NAME, f.name)); i.create_system = 3
            i.external_attr = (0o100755 if f.name == NAME else 0o100644) << 16
            i.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(i, f.read_bytes())
    print(ipa, ipa.stat().st_size, 'program', len(exe))


main('--legacy' in sys.argv)
