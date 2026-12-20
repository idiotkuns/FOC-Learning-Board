# FOC Scope Android 手机示波器/参数上位机

`FocScope` 是配合本工程 STM32F407 + MT6701 FOC 固件的 Android 蓝牙上位机。它把固件通过 JDY-31 SPP 蓝牙串口送出的参数实时画成示波器波形，并提供按钮和参数输入框，适合初学者边看波形边学习 FOC。

当前版本同时保留原来的实时示波器，并新增一个可左右拖动、可选择显示采样点数的历史回放示波器。固件还可以通过 USART1（PA9/PA10）以 2 Mbit/s 输出 VOFA+ JustFloat 波形，供 PC 端 VOFA+ 同时观测。

## 1. 安装包

- APK：[FocScope-1.1-debug.apk](../release/FocScope-1.1-debug.apk)
- 应用名：**FOC 示波器**
- 包名：`com.example.focscope`
- 最低系统：Android 6.0（API 23）
- 编译/目标：API 34
- 版本：1.1（versionCode 2，debug 签名，可直接安装调试）
- 源码：[android/FocScope](../android/FocScope)

安装方法：把 APK 发到 Android 手机，允许“安装未知应用”后安装。若手机提示“应用未安装”，请先卸载旧版本再装，或确认 Android 版本不低于 6.0。

已做静态安装校验：`apksigner verify --verbose` 通过 v1/v2 签名方案，`zipalign -c -v 4` 校验通过。当前工作环境没有 Android 真机或模拟器，**未做真机安装和界面运行测试**，请以手机实际安装结果为准。

> 注意：这是**上位机 App**，不是独立控制器。它必须和本工程新固件一起使用；旧固件没有 47 字节 V2 遥测帧。请先烧录 `release/foc_01-v1.1.hex`（仓库已包含）。

## 2. 第一次连接

1. 给 STM32 板上电，确认 JDY-31 已经接到 USART2 排针，且模块波特率为 **115200**（见 `JDY31_LED_README.md` 的 `AT+BAUD8` 说明）。
2. 在手机系统蓝牙里搜索并配对 **JDY-31-SPP**（默认配对码通常是 `1234`）。App 只使用系统已配对设备，不负责扫描和配对。
3. 打开 **FOC 示波器**，点右上角 **连接 JDY-31**，在列表里选择模块。
4. 连接成功后 App 自动发送：
   ```text
   FOC STREAM 100
   FOC STATUS
   ```
   顶部状态栏会显示“已连接 · 100 Hz”。
5. 断开时 App 先发送 `FOC STOP` 和 `FOC STREAM 0`，再关闭蓝牙连接，尽量保证手机离开后电机停止。

> 如果手机上已经运行旧版 App，请先卸载旧版再安装，避免旧解析器继续按 72 字节格式读新固件。

## 3. 界面说明

主界面底部有 4 个标签：**示波器 / 回放 / 控制 / 设置**。

### 3.1 示波器页（原来的实时示波器）

顶部 12 个参数卡片实时刷新：

- 转速（rpm）、位置（机械角 °）、**估算力矩**（N·m）、Iq（A）
- Id（A）、母线电压（V）、电角度（°）、当前模式
- 目标值、方向（±1）、极对数、电流上限（A）

状态行显示：

- `校准✓/—` 电流零漂校准状态
- `对齐✓/—` 编码器转子对齐状态
- `ENC✓/—` MT6701 是否有效
- MT6701 磁场状态：正常 / 磁场过强 / 磁场过弱 / 异常，以及按下、超速标志

示波器通道分为 7 个标签：

| 标签 | 通道 |
|---|---|
| 电流 | IA、IB、IC、ID、IQ、IREF |
| dq | ID、IQ、IREF |
| 速度 | 转速 |
| 角度 | 机械角、电角度 |
| 电压 | Vd、Vq（dq 电压，不是相电压） |
| PWM | 三相占空比 A/B/C（%） |
| 力矩 | 由 `Kt × Iq` 估算 |

操作：

- **暂停/继续**：暂停只冻结画面刷新，蓝牙数据仍在接收。
- **清空**：清空当前实时波形缓存。
- **5s/10s**：切换横轴时间窗口。
- **缓存**：2000 个采样点；100 Hz 时约 20 s，200 Hz 时约 10 s。
- **通道切换**：点击对应通道标签；不同通道共用 Y 轴自动缩放，便于比较相位。
- 曲线横轴的时间来自手机接收时间，蓝牙延迟和丢包可能造成轻微抖动。
- 实时波形始终跟随最新数据，原来的操作方式保持不变。

### 3.2 回放页（新增，可拖动历史波形）

- **缓存 60000 点**：100 Hz 时约 10 分钟，200 Hz 时约 5 分钟。蓝牙断线后仍可在手机内存里回看本轮已接收的数据。
- **左右拖动**：在波形区横向拖动可查看更早/更新的数据；纵向滑动仍交给外层滚动，不会误触发拖动。
- **显示点数**：点击“点数”按钮在 `500 / 1000 / 2000 / 5000 / 10000 / 20000 / 50000` 之间切换，默认显示 2000 点。点数越多，同一屏幕覆盖的时间越长。
- **回到最新**：拖动到历史区后画面会停在原地，点“回到最新”恢复实时跟随；也可以把波形拖回最右端。
- **通道**：回放页有独立的 7 组通道标签，不会改变实时页的通道选择。
- 顶部角标显示 `跟随实时` 或 `回放`，横轴时间以“距最新数据多少秒”显示。
- 回放数据使用绝对采样序号，环形缓存覆盖旧数据时不会突然跳转查看窗口。

### 3.3 控制页

- **STOP**：立即关闭 PWM 输出，保留校准和对齐状态。
- **CAL**：三相电流零点校准。电机会保持不动，但请先让电机静止。
- **ALIGN**：固定电角度 0，通入对齐电流，把转子拉到已知位置。**电机会动作**。
- **OPEN**：给定电频率（Hz）和电流（A），开环强拖。按钮为“启动/更新”，运行在 OPEN 时再次点击只更新目标。
- **TORQUE**：给定 q 轴电流（A），力矩/电流闭环。运行中再次点击只更新 Iq 给定。
- **SPEED**：给定转速（rpm），速度闭环。运行中再次点击只更新目标转速。
- **POS**：给定位置（°），位置闭环。运行中再次点击只更新目标角度，电机在运动中改角度不用先 STOP。
- **STATUS**：读取详细文本状态，显示在底部日志区。

重复“启动/更新”时固件不会重新启动 PWM，也不会复位电流环/速度环积分状态，适合边运行边小步修改目标。切换模式（例如 OPEN → SPEED）仍然必须先 STOP；修改极对数、方向、母线电压或角度偏置也必须先 STOP。

推荐顺序：

```text
STOP → CAL → ALIGN → OPEN 5 0.3 → STOP
              → TORQUE 0.2 → SPEED 100 → POS 90 → STOP
```

> 第一次不要直接给大电流或高转速。先确认电机固定牢靠，使用带限流功能的电源。

### 3.4 设置页

| 设置 | 对应命令 | 说明 |
|---|---|---|
| 极对数 | `FOC PP <1-32>` | 按电机铭牌/数极数修改；改后会取消对齐，需先 STOP |
| 电流上限 | `FOC LIMIT <0.05-3.0>` | 软件限流；运行时可调 |
| 母线电压 | `FOC VBUS <6-30>` | 固件不做母线电压测量，必须手动填写实际值；运行时需先 STOP |
| 编码器偏置 | `FOC OFFSET <deg>` | 一般用 ALIGN 自动完成，手动修改需谨慎；需先 STOP |
| 方向 | `FOC DIR 1/-1` | 改方向会使对齐失效，需要重新 ALIGN；需先 STOP |
| 遥测速率 | `FOC STREAM <0-200>` | 0 关闭；默认 100 Hz，高速可选 200 Hz |
| VOFA+ 输出频率 | `FOC VOFA <0-1000>` | 0 关闭 USART1 波形；默认 1000 Hz |
| Kt 力矩常数 | 仅 App 本地 | 默认 0.05 N·m/A，只用于 App 估算转矩，不发给固件 |

LED 区可以单独开关板载 LED1/LED2（`LED1 ON` 等命令），LED 与 FOC 控制互不影响。

### 3.5 USART1 → VOFA+ 串口波形

固件会同时在 USART1 上输出 16 通道 VOFA+ JustFloat 帧，适合在 PC 上边看波形边调参：

- 引脚：**PA9 = USART1_TX** 接 USB-TTL 的 RX；PA10 为 RX，接 USB-TTL 的 TX（当前固件只发送）。USB-TTL 和板子必须共地。
- 电平：必须使用 **3.3 V USB-TTL**，不要把 5 V 串口直接接到 PA9/PA10。
- 串口设置：**2000000 bit/s，8N1**。常见 CH340/CP2102 以 2 Mbit/s 为稳妥上限；如果适配器/线材不支持，请在 CubeMX 降低波特率后重新编译，并同步修改 VOFA+ 串口设置。
- VOFA+ 数据协议：**JustFloat**；帧尾 `00 00 80 7F`；16 个 little-endian float32。
- 通道顺序（第 0~15 通道）：
  `IA, IB, IC, ID, IQ, IQREF, VD, VQ, 转速 rpm, 位置 °, 电角度 °, 占空比 A %, 占空比 B %, 占空比 C %, 母线电压 V, 目标值`
- 默认输出 1000 Hz，可用设置页或命令 `FOC VOFA <0-1000>` 修改。`FOC VOFA` 只改变输出频率，不改变串口波特率。
- 用 `FOC STATUS` 或发 `FOC VOFA`（不带参数）可查询当前输出频率。普通串口助手看到二进制乱码是正常的。

> 板上没有 USB-UART 桥，VOFA+ 需要外接 USB-TTL。蓝牙 JDY-31 控制链路与 USART1 VOFA+ 链路可以同时工作。

## 4. 安全说明

- 本工程只有**软件电流限幅**，没有硬件过流保护。请使用带限流的电源，并确认板子功率地和 MCU 地连接可靠。
- `CAL`、`ALIGN` 期间不要用手碰电机；`ALIGN` 会主动吸住转子约 1 秒。
- 第一次调试建议按 `FOC_MT6701_README.md` 的流程执行，不要把 `FOC LIMIT` 设到 3 A 去试机。
- App 断开或手机锁屏不保证一定会停止，**离开前请手动按 STOP**。
- App 的“力矩”是 `Kt × Iq` 估算，固件没有真实转矩传感器；`Kt` 需按实际电机测量/估算后填写。
- 当前没有 Android 真机测试记录，首次上机请先在空载、低电流下确认方向、电流反馈和编码器读数的符号正确。
- 使用 USART1/VOFA+ 时只能用 3.3 V USB-TTL 并共地；串口模块和电机功率地之间避免形成大电流环路。

## 5. 遥测协议（V2，供二次开发/排查）

固件从 USART2 发送 **47 字节 V2 二进制帧**，与文本回复共用串口：

```text
AA 55 82 29 | 41 字节负载 | CRC16 低字节 | CRC16 高字节
```

- 全部多字节字段为**小端序**。
- CRC16 为 CRC16-CCITT-FALSE：poly=`0x1021`，init=`0xFFFF`，覆盖 `TYPE`、`LEN` 和 41 字节负载，共 43 字节（帧内偏移 2..44）。CRC 存在帧内偏移 45、46。
- 负载布局：

| 偏移（负载内） | 长度 | 字段 | 换算 |
|---:|---:|---|---|
| 0 | 2 | seq（u16） | 序号 |
| 2 | 1 | mode（u8） | 0 STOP / 1 CAL / 2 ALIGN / 3 OPEN / 4 TORQUE / 5 SPEED / 6 POS |
| 3 | 1 | flags（u8） | bit0 已校准，bit1 已对齐，bit2 编码器有效 |
| 4 | 1 | encoderStatus（u8） | MT6701 Mg 字段 |
| 5 | 1 | polePairs（u8） | 极对数 |
| 6 | 1 | direction（i8） | ±1 |
| 7 | 1 | reserved（u8） | 保留 |
| 8 | 2 | ia（i16） | mA，除以 1000 为 A |
| 10 | 2 | ib（i16） | 同上 |
| 12 | 2 | ic（i16） | 同上 |
| 14 | 2 | id（i16） | 同上 |
| 16 | 2 | iq（i16） | 同上 |
| 18 | 2 | iref（i16） | 同上 |
| 20 | 2 | vd（i16） | mV，除以 1000 为 V |
| 22 | 2 | vq（i16） | 同上 |
| 24 | 2 | speed（i16） | 0.1 rpm |
| 26 | 4 | mechanicalDeg（i32） | 0.01° |
| 30 | 2 | electricalDeg（u16） | 0.01° |
| 32 | 4 | target（i32） | 0.001，单位随模式：OPEN=Hz / TORQUE=A / SPEED=rpm / POS=° |
| 36 | 1 | dutyA（u8） | 0~255 映射 0~100% |
| 37 | 1 | dutyB（u8） | 同上 |
| 38 | 1 | dutyC（u8） | 同上 |
| 39 | 1 | vbus（u8） | 每 LSB 0.2 V |
| 40 | 1 | current_limit（u8） | 每 LSB 0.05 A |

- 最大速率 **200 Hz**；`FOC STREAM 0` 关闭遥测。App 连接后默认请求 100 Hz。
- 命令回复仍是 ASCII（如 `OK STREAM 100 HZ`、`OK VOFA 1000 HZ`、`ERR ARG`）。App 的解析器同时处理文本行和二进制帧，并能在丢失同步后重新找帧头。
- 固件实现：`firmware/Core/Inc/foc_telemetry.h`、`firmware/Core/Src/foc_telemetry.c`；App 解析器：`android/FocScope/app/src/main/java/com/example/focscope/FocProtocol.java`。
- 发送使用非阻塞环形缓冲；队列满时丢弃新的遥测帧，避免反压拖慢主循环。USART2 接收仍是中断环形缓冲，所以高频遥测不会漏键盘/蓝牙命令。

## 6. 从源码重新构建

APK 已经放在仓库 `release/` 目录，一般不需要重新编译。修改 App 后可在 Android Studio 中打开 `android/FocScope`，或使用已安装 JDK 17 和 Android SDK 的命令行环境构建。本工程包含 Gradle Wrapper（Gradle 8.7）。

```powershell
cd android\FocScope
.\gradlew.bat assembleDebug
```

- 需要：JDK 17、Android SDK Platform 34、Android build-tools 34.0.0。
- `ANDROID_HOME` 指向 Android SDK；也可以在本机创建不入库的 `local.properties`，例如 `sdk.dir=C:/Android/Sdk`。
- 首次使用 Gradle Wrapper 会下载 Gradle 8.7，需要联网。
- 构建配置：AGP 8.5.2、Gradle 8.7、compileSdk/targetSdk 34、minSdk 23、Java 8、无第三方依赖。
- 产物为 `android/FocScope/app/build/outputs/apk/debug/app-debug.apk`。

解析器主机测试（不依赖 Android 真机）：

```powershell
cd android
javac -encoding UTF-8 -d build\host-test `
  FocScope\app\src\main\java\com\example\focscope\FocProtocol.java `
  tests\FocProtocolTest.java
java -cp build\host-test com.example.focscope.FocProtocolTest
```

当前 V2 测试覆盖 CRC、全部字段、1/2/3/5/17/46 字节分片、ASCII 与二进制混合、坏帧重同步、垃圾前缀和模式名，共 58 项检查。`build/` 已由 `.gitignore` 忽略。

## 7. 常见问题

**连接后没有波形？**

- 确认固件是包含 V2 遥测的新版本；串口工具发 `FOC STREAM 100` 应返回 `OK STREAM 100 HZ`。
- 确认 App 顶部显示“已连接 · 100 Hz”；如果没有，检查是否被其他设备占用蓝牙、手机是否授予蓝牙连接权限。
- 用普通串口助手时看到二进制乱码是正常的；发 `FOC STREAM 0` 关闭。
- 如果只看到旧 72 字节数据，说明手机还在用旧 APK 或旧固件，请同时更新两边。

**回放页不能拖动/拖动方向不对？**

- 在波形区域左右拖动查看历史，纵向拖动仍用于滚动页面。
- 拖动后点“回到最新”恢复实时跟随；拖动到最右端也会重新跟随。
- 先确认实时页有数据；回放页缓存的是 App 启动后实际收到的数据。

**参数显示但电机不转？**

- 先 `FOC STOP`，检查 `CAL`、`ALIGN` 是否通过。
- `OPEN` 只需要 CAL；`TORQUE/SPEED/POS` 需要 CAL + ALIGN。
- 检查极对数、母线和电机三相接线。默认 7 对极和 12 V 必须按实际电机修改。
- 运行中修改同一模式的参数请点击“启动/更新”，切换模式仍需先 STOP。

**力矩显示不对？**

- 它是 `Kt × Iq` 估算值，不是实测转矩。请按电机 Kt 调整设置页的 Kt；没有 Kt 时以 Iq 电流为准。

**VOFA+ 没有波形/乱码？**

- 确认 USB-TTL 接在 PA9(TX1) 与 GND，使用 3.3 V 电平，并和电机功率地共地。
- VOFA+ 串口设置为 **2000000 8N1**，协议选 JustFloat；确认 16 个通道。
- 发 `FOC VOFA` 查询应返回 `VOFA=1000 HZ`；为 0 时发 `FOC VOFA 1000`。
- 适配器不支持 2 Mbit/s 时，把 CubeMX 的 USART1 波特率改低后重新编译，并在 VOFA+ 中选择相同波特率。

**App 闪退/界面错位？**

- 当前只在 Android 34 SDK 下编译，没有真机 UI 测试；不同厂商系统字体缩放可能影响网格/公式显示。请把异常截图和手机型号反馈以便修正。

## 8. 文件清单

| 文件 | 说明 |
|---|---|
| `release/FocScope-1.1-debug.apk` | 可直接安装的调试版 APK（当前 V2/回放版本） |
| `android/FocScope/` | Android 源码工程 |
| `android/FocScope/.../FocProtocol.java` | 47 字节 V2 遥测帧/ASCII 混合解析 |
| `android/FocScope/.../BluetoothSppService.java` | JDY-31 SPP 连接、发送队列 |
| `android/FocScope/.../ScopeView.java` | 实时自绘多通道示波器 |
| `android/FocScope/.../HistoryScopeView.java` | 60000 点可拖动历史示波器 |
| `android/FocScope/.../MainActivity.java` | 连接、实时/回放、控制、设置界面 |
| `android/tests/FocProtocolTest.java` | 解析器主机测试 |
| `firmware/Core/Src/foc_telemetry.c` | STM32 端 V2 遥测帧发送 |
| `firmware/Core/Src/uart_tx.c` | STM32 非阻塞串口发送环形缓冲 |
| `firmware/Core/Src/vofa.c` | USART1 VOFA+ JustFloat 16 通道输出 |
| `firmware/Core/Src/jdy31_led.c` | USART2 中断接收环形缓冲和命令处理 |
| `docs/FOC_MT6701_README.md` | 固件/接线/调参/VOFA 说明 |
