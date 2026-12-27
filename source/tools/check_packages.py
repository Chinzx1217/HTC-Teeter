"""Looks into the finished APK and IPA: signature, versions, alignment, architectures, names of the PC's folders. usage: python check_packages.py [apk] [ipa]"""
import io, os, plistlib, re, struct, subprocess, sys, zipfile
SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOP = os.path.dirname(SRC)
BT = r'E:\Android Studio SDK\build-tools\36.0.0'
LLVM = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin'
SYS = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\sysroot\usr\lib'
PRIVATE = [rb'(?i)users[\\/]+user', rb'(?i)E:[\\/]', rb'(?i)Ai Project', rb'(?i)chin[zx]', rb'(?i)C:[\\/]']


def run(*a):
    r = subprocess.run(a, capture_output=True, text=True, errors='replace')
    return r.returncode, r.stdout + r.stderr


def private(name, d):
    hit = [m.group()[:40] for p in PRIVATE for m in re.finditer(p, d) if name.rsplit('.', 1)[-1] not in ('pak', 'png', 'ogg', 'wav')]
    if hit: print('  !! PRIVATE TEXT in', name, hit[:4])


def apk():
    p = os.path.join(TOP, 'Teeter-1.0.apk')
    print('APK', os.path.getsize(p))
    for lo in ('9', '24', '35'):
        c, t = run(r'E:\Android Studio\jbr\bin\java.exe', '-jar', os.path.join(BT, 'lib', 'apksigner.jar'), 'verify', '--min-sdk-version', lo, '-v', p)
        print('  apksigner min', lo, 'exit', c, [l for l in t.splitlines() if 'true' in l or 'ERROR' in l or 'WARN' in l][:5])
    c, t = run(os.path.join(BT, 'zipalign.exe'), '-c', '-P', '16', '-v', '4', p); print('  zipalign 16 KB exit', c, t.strip().splitlines()[-1])
    c, t = run(os.path.join(BT, 'aapt2.exe'), 'dump', 'badging', p)
    print('\n'.join('  ' + l for l in t.splitlines() if re.match(r'package|minSdk|sdkVersion|targetSdk|uses-|application-label|launchable|native|supports-screens', l))[:2600])
    z = zipfile.ZipFile(p); assert z.testzip() is None
    for i in z.infolist():
        d = z.read(i); private(i.filename, d)
        if not i.filename.endswith('.so'): continue
        f = os.path.join(SRC, 'build', 'check.so'); open(f, 'wb').write(d)
        _, t = run(os.path.join(LLVM, 'llvm-readelf.exe'), '-l', '-d', '--dyn-symbols', '-W', f)
        al = {l.split()[-1] for l in t.splitlines() if l.strip().startswith('LOAD')}
        need = re.findall(r'\[(lib\S+)\]', t)
        und = [l.split()[-1].split('@')[0] for l in t.splitlines() if ' UND ' in l and len(l.split()) > 7]
        print('  %s %d bytes, LOAD align %s, needs %s, %d imports, DT_HASH %s, TEXTREL %s' % (i.filename, i.file_size, al, need, len(und), '(HASH)' in t, 'TEXTREL' in t))
        if 'armeabi' in i.filename: print('   ', ' '.join(sorted(und)))
        os.remove(f)


def ipa():
    p = os.path.join(TOP, 'Teeter-1.0.ipa')
    z = zipfile.ZipFile(p); assert z.testzip() is None
    print('IPA', os.path.getsize(p), len(z.namelist()), 'entries', sorted({n.split('/')[1] for n in z.namelist() if n.count('/') > 1}))
    A = 'Payload/Teeter.app/'
    info = plistlib.loads(z.read(A + 'Info.plist'))
    for k in ('CFBundleIdentifier', 'CFBundleShortVersionString', 'MinimumOSVersion', 'UIDeviceFamily', 'UISupportedInterfaceOrientations', 'UIRequiredDeviceCapabilities'): print('  ', k, info[k])
    names = {n[len(A):] for n in z.namelist() if n.startswith(A)}
    for key in ('CFBundleIcons', 'CFBundleIcons~ipad'):
        miss = [n for n in info[key]['CFBundlePrimaryIcon']['CFBundleIconFiles'] if n not in names]; print('  ', key, 'missing:', miss)
    from PIL import Image
    for e in info['UILaunchImages'] + info['UILaunchImages~ipad']:
        w, h = map(int, re.findall(r'\d+', e['UILaunchImageSize'])); land = e['UILaunchImageOrientation'] == 'Landscape'
        if not any(n.startswith(e['UILaunchImageName'] + s) for n in names for s in ('.', '@', '~')): print('   !! no launch picture', e)
    for n in sorted(names):
        d = z.read(A + n) if n else b''; private(n, d)
        if n.startswith('Icon'): print('  ', n, Image.open(io.BytesIO(d)).size, end=';')
    print()
    m = [i for i in z.infolist() if i.filename == A + 'Teeter'][0]; print('   program mode %o' % (m.external_attr >> 16))
    d = z.read(m); magic, n = struct.unpack_from('>II', d); assert magic == 0xCAFEBABE
    for i in range(n):
        cpu, sub, off, size, al = struct.unpack_from('>5I', d, 8 + 20 * i); s = d[off:off + size]
        nc, at = struct.unpack_from('<I', s, 16)[0], 32 if cpu >> 24 else 28; libs, mini, sig, pie = [], None, None, bool(struct.unpack_from('<I', s, 24)[0] & 0x200000)
        for _ in range(nc):
            c, sz = struct.unpack_from('<II', s, at)
            if c in (0xC, 0x80000018): o = struct.unpack_from('<I', s, at + 8)[0]; libs.append(s[at + o:at + sz].split(b'\0')[0].decode().rsplit('/', 1)[1])
            if c == 0x25: mini = struct.unpack_from('<II', s, at + 8)
            if c == 0x32: mini = struct.unpack_from('<III', s, at + 8)[1:]
            if c == 0x1D: sig = struct.unpack_from('<II', s, at + 8)
            at += sz
        print('   cpu %x/%d %d bytes, min %d.%d sdk %d.%d, PIE %s, signature %s, file type %d, libs %s' % (cpu, sub, size, mini[0] >> 16, mini[0] >> 8 & 255, mini[1] >> 16, mini[1] >> 8 & 255, pie, sig, struct.unpack_from('<I', s, 12)[0], libs))


for w in sys.argv[1:] or ('apk', 'ipa'): {'apk': apk, 'ipa': ipa}[w]()
