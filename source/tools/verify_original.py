"""Check HTC's signature on every file that extract.py uses.

The One X package is a system app: its program part was split off, so apksigner refuses the package as a whole.
The signature itself covers each file on its own: CERT.RSA signs CERT.SF, CERT.SF covers MANIFEST.MF, which
holds the digest of each file."""
import base64, hashlib, os, re, subprocess, sys, tempfile, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
APK = os.path.join(ROOT, 'original (HTC, private)', 'apk')
OPENSSL = r'E:\Tools\msys64\usr\bin\openssl.exe'


def entries(b):
    b = b.replace(b'\r\n ', b'').replace(b'\r\n', b'\n')
    return [dict(l.split(b': ', 1) for l in p.split(b'\n') if b': ' in l) for p in b.split(b'\n\n') if p.strip()]


def digest(d, data, suffix=b''):
    for k, h in ((b'SHA1-Digest', 'sha1'), (b'SHA-256-Digest', 'sha256')):
        if k + suffix in d:
            return base64.b64decode(d[k + suffix]) == hashlib.new(h, data).digest()
    return None


for f in ('ia_b.apk', 'gh.apk'):
    z = zipfile.ZipFile(os.path.join(APK, f))
    mf, sf = z.read('META-INF/MANIFEST.MF'), z.read('META-INF/CERT.SF')
    with tempfile.TemporaryDirectory() as t:
        for n, b in (('sf', sf), ('rsa', z.read('META-INF/CERT.RSA'))):
            open(os.path.join(t, n), 'wb').write(b)
        r = subprocess.run([OPENSSL, 'cms', '-verify', '-inform', 'DER', '-in', 'rsa', '-content', 'sf', '-binary', '-noverify', '-out', 'x', '-certsout', 'c'],
                           cwd=t, capture_output=True, text=True)
        c = subprocess.run([OPENSSL, 'x509', '-in', 'c', '-noout', '-subject', '-fingerprint', '-sha256'], cwd=t, capture_output=True, text=True)
    print(f, 'CERT.RSA over CERT.SF:', 'OK' if r.returncode == 0 else 'BAD ' + r.stderr[:200])
    print(c.stdout.strip())
    print(' MANIFEST.MF against CERT.SF:', digest(entries(sf)[0], mf, b'-Manifest'))
    ok, bad = 0, []
    listed = {e[b'Name'].decode(): e for e in entries(mf) if b'Name' in e}
    for n in z.namelist():
        if n.startswith('META-INF/') or n.endswith('/'):
            continue
        if n in listed and digest(listed[n], z.read(n)):
            ok += 1
        else:
            bad.append(n)
    print(' files with a matching signed digest:', ok, 'not matching:', bad, 'signed but absent:', sorted(set(listed) - set(z.namelist())))
