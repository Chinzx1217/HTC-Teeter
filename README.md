<p align="center"><img src="art/icon.png" width="112" alt="陶土色迷宫 App 图标"></p>
<h1 align="center">HTC Teeter</h1>
<p align="center">在六座陶土色迷宫里，倾斜手中的棋盘，让银色滚珠绕过深坑，落入绿色终点。</p>
<p align="center"><a href="https://github.com/Chinzx1217/HTC-Teeter/releases/latest">下载安装包</a></p>

## 玩一局

握住手机，轻轻向要前进的方向倾斜。也可以按住棋盘，向目标方向拖动；拖得越远，滚珠加速越快。桌面浏览器支持方向键。落入深色洞会回到本关起点，进入绿色杯口即可过关。完成第六关后会回到第一关。

<p align="center"><img src="art/first-light.png" width="42%" alt="第一关 First light 的游戏画面"> &nbsp; <img src="art/twin-pools.png" width="42%" alt="第五关 Twin pools 的游戏画面"></p>

## 下载与兼容范围

| 安装包 | 构建目标 | 安装方式 |
| --- | --- | --- |
| Android APK | Android 1.0（API 1）为最低声明版本，使用 Android 17（API 37）SDK 编译。纯 DEX，不依赖 CPU 专用动态库 | 下载 APK，在设备上打开并允许安装 |
| Universal IPA | armv7 从 iOS 6.0 起，arm64 从 iOS 7.0 起。包含 iPhone、iPad 设备声明 | 使用自己的证书和描述文件签名后安装 |
| Legacy IPA · 实验版 | armv6，部署目标 iPhone OS 2.0，供早期设备试用 | 用适合设备及系统的签名方式安装 |
| 单文件网页版 | 同一套关卡和操作逻辑 | 在支持 JavaScript 的浏览器中打开 game.html |

已检查 APK 的 v1/v2/v3 签名、DEX 格式、IPA 架构和设备声明，并在桌面浏览器验证输入、碰撞、掉坑重置和六关切换。最低版本是构建目标。此次发布尚未逐版进行手机或平板实测；早期系统的 WebKit、传感器、音频和本地进度存储尤其需要验证。iPhone OS 1.x 没有本项目可提供的常规 IPA 安装路径。

## 源码与构建

直接打开 `game.html` 即可游玩和修改关卡。`gates` 数组定义每道墙的缺口位置。游戏以本地 HTML 运行，Android 和 iOS 的薄封装负责显示游戏并传入倾斜数据。

Windows 构建使用 Python 3、Pillow、Android SDK（Platform 37、Build Tools 36.0.0）和 JDK。配置 `ANDROID_HOME`、`JAVA_HOME` 后运行：

```powershell
python tools/art.py
python tools/build_android.py
```

iOS 交叉构建还需要 NDK r23c 的 LLVM、Apple 的 iPhoneOS 9.3 和 12.4 SDK、Windows 版 ld64 与 ld64.lld。按本机安装位置设置脚本顶部的工具路径。早期版另需包含 armv6 的 iOS 启动对象 `crt1.o`，通过环境变量 `IOS_LEGACY_CRT` 指向它。

```powershell
python tools/art.py
python tools/build_ios.py
python tools/build_ios.py --legacy
```

成品位于 `dist/`。Android 签名密钥保存在本地 `signing/`，升级同一应用时需使用同一把密钥。

## 关于项目

独立社区作品，与 HTC 官方无隶属关系。游戏的关卡、棋盘、图标和音效均为此开源版本制作。代码与原创素材采用 [MIT 许可证](LICENSE)。

