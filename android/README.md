# FocScope Android 上位机

`FocScope` 是 STM32F407 + MT6701 FOC 工程的 Android 蓝牙示波器/参数上位机，使用 Java 编写，不依赖第三方库。

## 构建

环境要求：

- JDK 17
- Android SDK Platform 34
- Android build-tools 34.0.0
- Android Studio 或 Gradle 8.7

本目录包含 Gradle Wrapper。在仓库根目录执行：

```powershell
cd android\FocScope
.\gradlew.bat assembleDebug
```

产物：`FocScope/app/build/outputs/apk/debug/app-debug.apk`。

> 首次运行 Wrapper 会从 `services.gradle.org` 下载 Gradle 8.7，需要网络。若网络受限，可直接使用本机已安装的 Gradle 8.7 执行 `gradle assembleDebug`（仍需 JDK 17 和 Android SDK 34）。

若使用 Android Studio，可直接打开 `android/FocScope`。`local.properties` 为机器相关文件，不入库；可设置 `ANDROID_HOME`，或在本机创建自己的 `local.properties`：

```properties
sdk.dir=C:/Android/Sdk
```

## 主机解析测试

```powershell
cd android
javac -encoding UTF-8 -d build\host-test `
  FocScope\app\src\main\java\com\example\focscope\FocProtocol.java `
  tests\FocProtocolTest.java
java -cp build\host-test com.example.focscope.FocProtocolTest
```

当前测试共 58 项检查。

## 预编译 APK

`../release/FocScope-1.1-debug.apk`，版本 1.1，debug 签名，仅用于学习调试。

## 使用说明

完整连接步骤、界面说明、控制流程和 V2 协议见 [../docs/FOC_ANDROID_SCOPE_README.md](../docs/FOC_ANDROID_SCOPE_README.md)。
