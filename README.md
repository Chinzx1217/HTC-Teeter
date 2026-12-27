<p align="center"><img src="media/teeter-icon.png" width="80" alt="Teeter 图标"></p>
<h1 align="center">Teeter</h1>
<p align="center"><a href="https://github.com/Chinzx1217/HTC-Teeter/releases/tag/v1.0.1">下载 Android 和 iOS 安装包</a></p>

一颗钢珠，32 座迷宫。横握设备，轻轻倾斜，让钢珠绕开黑洞，滚进绿色终点。

## 游戏画面

![项目内的第一关渲染图](media/level-1.png)

MobyGames 收录了 Android 原版的 800 × 480 截图，由 GTramp 于 2012 年提交。可查看[标题画面](https://www.mobygames.com/game/54109/teeter/screenshots/android/538247/)、[早期关卡](https://www.mobygames.com/game/54109/teeter/screenshots/android/538243/)和[完整图集](https://www.mobygames.com/game/54109/teeter/screenshots/)。这些图片用于回顾原版画面。

## 移植版本

本项目对应 HTC One X 版 Teeter 的 32 关移植。Android 版本通过倾斜控制钢珠，撞墙、落洞和过关会触发震动。iPhone 和 iPad 采用横屏布局，棋盘保持原始比例。

| 发布文件 | 架构 | 部署目标 |
| --- | --- | --- |
| Android APK | ARMv7、ARM64、x86、x86_64 | 最低声明 Android 2.0，目标 Android 17；需要 OpenGL ES 2.0 |
| iPhone / iPad · 32 位 IPA | armv7 | iOS 4.3 起 |
| iPhone / iPad · 64 位 IPA | arm64 | iOS 7.0 起 |

部署目标来自构建配置，尚未逐版完成真机验证。IPA 安装前需使用适合设备的签名。

## 工程资料

[游戏引擎和关卡表](source/engine) · [Android 工程](source/android) · [iOS 工程](source/ios) · [资源文件](source/assets) · [构建工具](source/tools) · [测试和渲染图](source/test)

[原项目使用说明](docs/原项目使用说明.txt)记录了最初版本的操作方式和目录结构。当前安装包的架构和部署目标见上表。构建脚本使用 Windows 工具链，需按本机安装位置配置 Android SDK、NDK、JDK、iOS SDK 和链接器。iOS 构建还需提供脚本引用的 iOS 符号索引。
