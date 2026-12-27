"""Build a portable DEX-only APK and sign it with a private local keystore."""
import os
import shutil
import subprocess
import zipfile
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("ANDROID_HOME", r"E:\Android Studio SDK"))
jdk = Path(os.environ.get("JAVA_HOME", r"E:\Android Studio\jbr")) / "bin"
bt = sdk / "build-tools/36.0.0"
jar = sdk / "platforms/android-37.0/android.jar"
build = root / "build/android"
build.mkdir(parents=True, exist_ok=True)
dist = root / "dist"
dist.mkdir(exist_ok=True)
os.chdir(build)

def run(*args):
    subprocess.run([str(arg) for arg in args],check=True)

for folder in ["classes", "assets", "res/drawable"]:
    Path(folder).mkdir(parents=True,exist_ok=True)
Image.open(root/"art/icon.png").resize((72,72),Image.Resampling.LANCZOS).save("res/drawable/icon.png")
shutil.copyfile(root/"game.html","assets/game.html")
Path("AndroidManifest.xml").write_text('''<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.chinzx.teeter" android:versionCode="1" android:versionName="1.0">
<uses-sdk android:minSdkVersion="1" android:targetSdkVersion="37"/>
<application android:label="HTC Teeter" android:icon="@drawable/icon" android:theme="@android:style/Theme.Black.NoTitleBar.Fullscreen">
<activity android:name=".Teeter" android:exported="true" android:screenOrientation="portrait"><intent-filter><action android:name="android.intent.action.MAIN"/><category android:name="android.intent.category.LAUNCHER"/></intent-filter></activity>
</application></manifest>''')
run(bt/"aapt.exe","package","-f","-M","AndroidManifest.xml","-S","res","-A","assets","-I",jar,"-F","base.apk")
run(jdk/"javac.exe","-source","8","-target","8","-bootclasspath",jar,"-d","classes",root/"android/Teeter.java")
run(jdk/"java.exe","-cp",bt/"lib/d8.jar","com.android.tools.r8.D8","--min-api","1","--lib",jar,"--output",".",*Path("classes").rglob("*.class"))
with zipfile.ZipFile("base.apk","a",zipfile.ZIP_DEFLATED) as package:
    package.write("classes.dex")
run(bt/"zipalign.exe","-f","4","base.apk","aligned.apk")
private = root / "signing"
private.mkdir(exist_ok=True)
key = private/"release.p12"
password = private/"password.txt"
if not key.exists():
    import secrets
    password.write_text(secrets.token_urlsafe(28))
    run(jdk/"keytool.exe","-genkeypair","-keystore",key,"-storepass:file",password,"-alias","release","-keyalg","RSA","-keysize","2048","-validity","12000","-dname","CN=HTC Teeter Community Build")
apk = dist/"HTC-Teeter-1.0.apk"
run(jdk/"java.exe","-jar",bt/"lib/apksigner.jar","sign","--ks",key,"--ks-pass","file:"+str(password),"--v1-signing-enabled","true","--v4-signing-enabled","false","--out",apk,"aligned.apk")
run(jdk/"java.exe","-jar",bt/"lib/apksigner.jar","verify","--verbose",apk)

