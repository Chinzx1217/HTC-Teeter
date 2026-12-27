"""Teeter.apk without Gradle: NDK r23c clang, javac, d8, aapt2, zipalign, apksigner. usage: python build_android.py"""
import ctypes, os, secrets, shutil, subprocess, sys, zipfile
SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOP = os.path.dirname(SRC)
AND = os.path.join(SRC, 'android')
B = os.path.join(SRC, 'build', 'android')
SDK = r'E:\Android Studio SDK'
BT = os.path.join(SDK, 'build-tools', '36.0.0')
JAR = os.path.join(SDK, 'platforms', 'android-37.0', 'android.jar')
JB = r'E:\Android Studio\jbr\bin'
LLVM = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin'
MIN, TARGET = '5', '37'
ABIS = {'armeabi-v7a': ('armv7a-linux-androideabi16', ['-mthumb']), 'arm64-v8a': ('aarch64-linux-android21', []),
        'x86': ('i686-linux-android16', []), 'x86_64': ('x86_64-linux-android21', [])}
k = ctypes.windll.kernel32                                   # stay out of the way: idle priority, one thread
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
k.SetProcessAffinityMask(ctypes.c_void_p(k.GetCurrentProcess()), ctypes.c_size_t(4))


def run(*a, **kw):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, errors='replace', **kw)
    if r.stdout.strip() or r.stderr.strip():
        print((r.stdout + r.stderr).strip()[:3000])
    if r.returncode:
        sys.exit('FAILED: ' + os.path.basename(str(a[0])) + ' ' + str(a[-1]))
    return r.stdout


def main():
    if os.path.isdir(B):
        shutil.rmtree(B)                                     # only this script's own output folder
    res, cls = os.path.join(B, 'res'), os.path.join(B, 'cls')
    os.makedirs(os.path.join(res, 'raw')); os.makedirs(cls)
    run(sys.executable, os.path.join(SRC, 'tools', 'icons.py'), res, os.path.join(SRC, 'build', 'ios-icons'))
    shutil.copy(os.path.join(SRC, 'assets', 'teeter.pak'), os.path.join(res, 'raw', 'teeter.pak'))
    for n in ('hole', 'level_complete', 'game_complete'):
        shutil.copy(os.path.join(SRC, 'assets', 'snd', n + '.ogg'), os.path.join(res, 'raw'))
    libs = []
    for abi, (target, extra) in ABIS.items():
        so = os.path.join(B, 'lib', abi, 'libteeter.so')
        os.makedirs(os.path.dirname(so))
        run(os.path.join(LLVM, 'clang.exe'), '--target=' + target, *extra, '-shared', '-fPIC', '-O2', '-Wall', '-Wextra', '-ffp-contract=off', '-fno-builtin-sinf', '-fno-builtin-cosf', '-fvisibility=hidden',
            '-ffile-prefix-map=%s=.' % SRC, '-s', '-Wl,-soname,libteeter.so', '-Wl,--hash-style=both', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined', '-Wl,--build-id=none',
            '-o', so, 'engine/game.c', 'engine/view_gl.c', 'android/jni.c', '-lGLESv2', '-lz', '-lm', cwd=SRC)
        libs.append((abi, so))
    run(os.path.join(BT, 'aapt2.exe'), 'compile', '--dir', res, '-o', os.path.join(B, 'res.zip'))
    base = os.path.join(B, 'base.apk')
    run(os.path.join(BT, 'aapt2.exe'), 'link', '-I', JAR, '--manifest', os.path.join(AND, 'AndroidManifest.xml'), '--min-sdk-version', MIN, '--target-sdk-version', TARGET,
        '-0', 'pak', '-0', 'ogg', '--java', os.path.join(B, 'gen'), '-o', base, os.path.join(B, 'res.zip'))
    java = [os.path.join(d, f) for r in (os.path.join(AND, 'java'), os.path.join(B, 'gen')) for d, _, fs in os.walk(r) for f in fs if f.endswith('.java')]
    run(os.path.join(JB, 'javac.exe'), '-source', '8', '-target', '8', '-Xlint:-options', '-g:none', '-bootclasspath', JAR, '-d', cls, *java)
    run(os.path.join(JB, 'java.exe'), '-cp', os.path.join(BT, 'lib', 'd8.jar'), 'com.android.tools.r8.D8', '--release', '--min-api', MIN, '--lib', JAR, '--output', B,
        *[os.path.join(d, f) for d, _, fs in os.walk(cls) for f in fs])
    with zipfile.ZipFile(base, 'a', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(os.path.join(B, 'classes.dex'), 'classes.dex')
        for abi, so in libs:
            z.write(so, 'lib/%s/libteeter.so' % abi)
    run(os.path.join(BT, 'zipalign.exe'), '-f', '-P', '16', '4', base, os.path.join(B, 'aligned.apk'))
    # own key, made for this app only
    s = os.path.join(SRC, 'signing')
    if not os.path.exists(os.path.join(s, 'teeter.p12')):
        os.makedirs(s, exist_ok=True)
        open(os.path.join(s, 'password.txt'), 'w').write(secrets.token_urlsafe(24))
        run(os.path.join(JB, 'keytool.exe'), '-genkeypair', '-storetype', 'PKCS12', '-keystore', 'teeter.p12', '-storepass:file', 'password.txt', '-alias', 'teeter',
            '-keyalg', 'RSA', '-keysize', '2048', '-sigalg', 'SHA256withRSA', '-validity', '20000', '-dname', 'CN=Tilt board', cwd=s)
    run(os.path.join(JB, 'java.exe'), '-jar', os.path.join(BT, 'lib', 'apksigner.jar'), 'sign', '--ks', os.path.join(s, 'teeter.p12'), '--ks-pass', 'file:' + os.path.join(s, 'password.txt'),
        '--ks-key-alias', 'teeter', '--min-sdk-version', MIN, '--v1-signing-enabled', 'true', '--v4-signing-enabled', 'false', '--v1-signer-name', 'TEETER',
        '--out', 'build/android/Teeter.apk', 'build/android/aligned.apk', cwd=SRC)
    out = os.path.join(TOP, 'Teeter-1.0.apk')
    shutil.copyfile(os.path.join(B, 'Teeter.apk'), out)
    print(out, os.path.getsize(out))


main()
