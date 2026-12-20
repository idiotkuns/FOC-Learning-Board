# STM32F407 + MT6701 FOC 学习工程说明

本项目在原有 STM32F407VET6 开发板上加入了 MT6701 磁编码器和一套完整的 FOC（磁场定向控制）程序，支持：

- 开环强拖（`FOC OPEN`）
- 力矩/电流闭环（`FOC TORQUE`）
- 速度闭环（`FOC SPEED`）
- 位置闭环（`FOC POS`）
- 14 位 MT6701 编码器（SSI 模式）
- 20 kHz PWM、20 kHz 电流环、1 kHz 速度/位置外环
- 通过 JDY-31 蓝牙串口发送命令、查看状态；USART2 遥测最高 200 Hz
- USART1（PA9/PA10）以 2 Mbit/s 输出 VOFA+ JustFloat，可外接 USB-TTL 示波
- Android 手机示波器上位机（实时波形、60000 点历史缓存回放、参数查看和运行中目标修改）
- 电流零漂校准、转子对齐、软件限流和编码器异常保护

程序按“适合初学者学习”的方式组织：代码分块清晰，关键计算都有注释，并提供了分步调试流程。

> 安全说明：本工程没有硬件过流保护电路，只有软件电流限幅。第一次上电请使用带限流的电源，电机固定牢靠，先按本说明做校准和对齐，不要直接给高速/大电流指令。

---

## 1. 信号与引脚

### 1.1 MCU 资源

| 功能 | MCU 引脚 | 板上网络 | 说明 |
|---|---|---|---|
| USART2 TX | PA2 | PA2(TX2) | 接 JDY-31 的 RX |
| USART2 RX | PA3 | PA3(RX2) | 接 JDY-31 的 TX |
| USART1 TX | PA9 | PA9(TX1) | 接外接 USB-TTL 的 RX，VOFA+ JustFloat |
| USART1 RX | PA10 | PA10(RX1) | 接外接 USB-TTL 的 TX（当前固件只发送，预留） |
| LED1 | PB1 | PB1 | 低电平点亮 |
| LED2 | PC5 | PC5 | 低电平点亮 |
| MT6701 DO | PB6 | A/SDA/DO | SSI 数据输入，内部上拉 |
| MT6701 CLK | PB7 | B/SCL/CLK | SSI 时钟输出 |
| MT6701 CSN | PB9 | Z/SSI_CSN | SSI 片选，低有效 |
| 电机 U 相上桥 | PE9 | INHA | TIM1_CH1 |
| 电机 U 相下桥 | PE8 | INLA | TIM1_CH1N |
| 电机 V 相上桥 | PE11 | INHB | TIM1_CH2 |
| 电机 V 相下桥 | PE10 | INLB | TIM1_CH2N |
| 电机 W 相上桥 | PE13 | INHC | TIM1_CH3 |
| 电机 W 相下桥 | PE12 | INLC | TIM1_CH3N |
| U 相电流采样 | PC0 | OUTA | ADC1_IN10 |
| V 相电流采样 | PC1 | OUTB | ADC1_IN11 |
| W 相电流采样 | PC2 | OUTC | ADC1_IN12 |
| 外部晶振 | PH0 / PH1 | 8 MHz 晶振 | HSE |

### 1.2 电机和电源

- 电机三相接板上的 `M_UOUT`、`M_VOUT`、`M_WOUT`（对应代码里的 A/B/C 相）。
- 默认按 **12 V 电机母线**配置。若板子实际母线电压不是 12 V，请先用 `FOC VBUS <实际电压>` 修改（范围 6~30 V）。
- 电流采样使用 10 mΩ 低边电阻和 50 倍增益放大器，零点为 1.65 V，满量程约 ±3.3 A。
- 栅极驱动芯片为 DRV8300D，控制逻辑**同相**（高电平有效）。

### 1.3 MT6701 编码器接线

推荐使用板载 MT6701（U8）：

- VDD：3.3 V
- GND：GND
- DO（A/SDA/DO）：接 PB6
- CLK（B/SCL/CLK）：接 PB7
- CSN（Z/SSI_CSN）：接 PB9

板上 R15 不焊，编码器工作在 **SSI 模式**。如果外接 MT6701，按相同网络接入即可；不要把编码器信号接到 5 V。

编码器分辨率：14 位角度，即 360° / 16384 = **0.02197°**。

### 1.4 蓝牙串口

- USART2 当前波特率为 **115200，8N1**（JDY-31 蓝牙数据口）。
- JDY-31 出厂默认通常为 9600；如果模块还是 9600，请先用串口助手发送 `AT+BAUD8` 把模块改为 115200。
- 蓝牙串口使用透传模式：每条命令以回车/换行结尾，例如 `FOC STATUS\r\n`。
- USART2 接收使用中断和环形缓冲；发送也改成了非阻塞环形缓冲，所以高频遥测不会阻塞命令解析。
- `FOC STREAM <0-200>` 向 USART2 发送 **47 字节 V2 紧凑遥测帧**，最高 **200 Hz**，App 默认 100 Hz。普通串口助手看到乱码属于正常现象，发 `FOC STREAM 0` 即可关闭。
- USART1 配置为 **2000000 bit/s，8N1**，引脚 **PA9(TX)/PA10(RX)**，连续输出 VOFA+ JustFloat 波形。板上没有 USB-UART 桥，需要外接 3.3 V USB-TTL（TX 接 PA9，GND 共地）。2 Mbit/s 是常见 CH340/CP2102 的稳妥上限；若 USB-TTL 和线材支持更高，可在 CubeMX 中另行提高并匹配上位机串口设置。

---

## 2. CubeMX 硬件配置

配置文件是仓库中的 `firmware/foc 01.ioc`，已经包含以下配置。若用 CubeMX 重新生成，请先确认这些参数没有被改掉。

### 2.1 时钟

- HSE：8 MHz
- PLLM = 8，PLLN = 336，PLLP = 2，PLLQ = 7
- SYSCLK = HCLK = 168 MHz
- APB1 = 42 MHz，APB1 Timer = 84 MHz
- APB2 = 84 MHz，APB2 Timer = 168 MHz
- ADC 时钟 = PCLK2 / 4 = 21 MHz

### 2.2 TIM1（三相 PWM）

- 计数模式：Center Aligned Mode 1
- Prescaler = 0
- Period（ARR）= 4199
- PWM 频率 = 168 MHz / (2 × 4200) = **20 kHz**
- Repetition Counter = 1
- Deadtime（死区）= 80 个 TIM1 时钟周期，约 476 ns；DRV8300D 内部还有约 215 ns 死区
- CH1/CH1N = PE9 / PE8，CH2/CH2N = PE11 / PE10，CH3/CH3N = PE13 / PE12
- PWM 模式：PWM1；初始占空比 50%
- TRGO：OC4REF
- CH4：PWM Generation No Output，用于产生 ADC 触发信号
- CH4 CCR = 3840

### 2.3 ADC1（三相电流注入采样）

- 注入通道 3 个，顺序：IN10（PC0）→ IN11（PC1）→ IN12（PC2）
- 采样时间：15 ADC 周期
- 注入触发：TIM1_TRGO，**下降沿**
- 注入转换完成中断：使能，NVIC 优先级 1
- 规则通道 1 个（用于配置合法性，实际不使用）
- 12 位分辨率，右对齐

### 2.4 采样时序为什么要这样做

低边电流采样只能在对应下桥导通时测量。20 kHz、中心对齐使能后，计数器波峰附近三相下桥同时导通。

- CH4 的 OC4REF 在向上计数到 3840 时产生下降沿，距离波峰还有约 2.14 µs。
- ADC 三个注入通道顺序转换，约在波峰后 1.7 µs 完成，早于高占空比时上桥再次导通。
- 因此占空比被限制在 0.02~0.85，保证低边采样窗口。

> 注：三个电流是顺序采样，不是严格同一时刻，对于学习 FOC 足够；如果以后需要更高精度，可以改用多个 ADC 同步注入采样。

### 2.5 USART1（VOFA+ 波形输出）

- 引脚：PA9 = USART1_TX，PA10 = USART1_RX（AF7）
- 波特率：2000000，8N1
- 只使用 TX；RX 已配置但当前固件不解析
- NVIC：USART1 中断优先级 2，用于非阻塞发送
- 输出格式：VOFA+ JustFloat，16 个 float32 + 帧尾 `00 00 80 7F`
- 通道顺序：IA、IB、IC、ID、IQ、IQREF、VD、VQ、转速、位置、电角度、占空比 A/B/C、母线电压、目标值
- 默认 1000 Hz，可用 `FOC VOFA <0-1000>` 修改

---

## 3. FOC 程序结构

### 3.0 原理速览

FOC 的核心是“让电流一直作用在正确的方向上”：

1. 用三相电流 `ia/ib/ic` 做 Clarke 变换，得到静止坐标系 `iα/iβ`。
2. 用编码器电角度做 Park 变换，得到旋转坐标系 `id/iq`。
3. `id` 通常控制为 0（不产生额外磁场），`iq` 与电机转矩成正比。
4. 两个电流 PI 控制器输出 `vd/vq`。
5. 逆 Park 变换回 `vα/vβ`，再通过 SVPWM（这里用 min/max 零序注入法）得到三相占空比。
6. 速度环输出 `iq` 给定；位置环输出速度给定，再交给速度环。
7. 开环模式不使用编码器角度，而是让程序自己产生一个旋转电角度，强制电机跟随。

本工程的 20 kHz 电流环在 ADC 注入转换完成中断中执行；速度环和位置环每 20 个电流环周期（1 kHz）执行一次。这样既有足够高的电流响应速度，也不会让低速外环占用过多中断时间。

### 3.1 主要文件

| 文件 | 作用 |
|---|---|
| `firmware/Core/Inc/mt6701.h` | MT6701 接口 |
| `firmware/Core/Src/mt6701.c` | SSI 时序、CRC-6 校验、角度/状态解析 |
| `firmware/Core/Inc/foc_config.h` | 全部硬件/控制参数宏 |
| `firmware/Core/Inc/foc.h` | FOC 对外接口 |
| `firmware/Core/Src/foc.c` | FOC 核心：采样、坐标变换、PI、SVPWM、状态机 |
| `firmware/Core/Inc/foc_cli.h` | 串口 FOC 命令接口 |
| `firmware/Core/Src/foc_cli.c` | `FOC ...` 命令解析 |
| `firmware/Core/Inc/foc_telemetry.h` | 手机示波器 47 字节 V2 遥测帧定义 |
| `firmware/Core/Src/foc_telemetry.c` | 47 字节紧凑遥测帧组装、CRC16 与分数相位调度 |
| `firmware/Core/Inc/uart_tx.h` / `firmware/Core/Src/uart_tx.c` | USART 非阻塞发送环形缓冲（USART1/USART2 共用） |
| `firmware/Core/Inc/vofa.h` / `firmware/Core/Src/vofa.c` | USART1 VOFA+ JustFloat 16 通道输出 |
| `firmware/Core/Src/main.c` | 初始化顺序：USART2 → USART1 → JDY31 → FOC → 遥测 → VOFA |
| `firmware/Core/Src/jdy31_led.c` | 蓝牙命令收发（中断接收环形缓冲 + 非阻塞发送），FOC 命令优先分发 |

### 3.2 控制流程

1. **ADC 注入转换完成中断**（20 kHz）：
   - 读取 U/V/W 三相电流
   - 读取 MT6701 角度
   - 计算电角度、Clarke/Park 变换
   - 执行 dq 轴电流 PI
   - 逆 Park、SVPWM 得到三相占空比
   - 更新 TIM1 占空比
2. **速度计算**（每 20 个中断，1 kHz）：
   - 用编码器角度差分计算机械转速
3. **外环**（1 kHz）：
   - 速度环 PI 输出 Iq 给定
   - 位置环 P 输出速度给定，速度环 PI 输出 Iq 给定
4. **主循环**：
   - 处理 JDY-31 串口命令
   - 按设定速率排队发送 47 字节 V2 二进制遥测帧（最高 200 Hz，App 默认 100 Hz）
   - 按设定速率排队发送 USART1 VOFA+ JustFloat 16 通道帧（默认 1000 Hz）
   - 更新状态、LED、命令输出
   - 发送环形缓冲满时丢弃新遥测帧，不阻塞 20 kHz 电流环和命令处理

### 3.3 控制模式

| 模式 | 说明 | 需要校准 | 需要对齐 |
|---|---|---|---|
| `STOP` | 关闭 PWM 输出，但 PWM 定时器和 ADC 采样仍运行 | 否 | 否 |
| `CAL` | 关闭输出，采样三相电流零点 | 否 | 否 |
| `ALIGN` | 固定电角度 0，通入 0.8 A 将转子拉到已知位置 | 是 | — |
| `TORQUE` | 力矩/电流闭环，给定 Iq 电流 | 是 | 是 |
| `SPEED` | 速度闭环 | 是 | 是 |
| `POS` | 位置闭环 | 是 | 是 |
| `OPEN` | 开环强拖，给定电频率和电流 | 是 | 否 |

说明：

- 力矩环本质上就是 **q 轴电流环**。没有电机转矩常数时，直接给电流（A）比给 Nm 更实用；Iq 与实际转矩成正比。
- 开环不需要编码器对齐，但仍需先做电流零点校准；开环转动时编码器角度仍会被读取，可用于观察跟随情况。
- 修改 `FOC PP` 或 `FOC DIR` 后，程序会使对齐失效，需要重新执行 `FOC ALIGN`。

---

## 4. 串口命令

所有命令均通过 USART2（JDY-31 透传）发送。建议用串口助手发送带换行的命令。

### 4.1 命令表

| 命令 | 说明 |
|---|---|
| `FOC HELP` 或 `FOC ?` | 显示命令帮助 |
| `FOC STATUS` | 显示模式、校准/对齐状态、编码器状态、电压、电流、位置、转速、占空比 |
| `FOC STREAM <0-200>` | 设置 USART2 V2 二进制遥测速率（Hz），0 关闭；手机 App 默认使用 100 Hz。不带参数时查询当前速率 |
| `FOC VOFA <0-1000>` | 设置 USART1 VOFA+ JustFloat 输出速率（Hz），0 关闭；默认 1000 Hz。不带参数时查询当前速率 |
| `FOC CAL` | 校准三相电流零点；需先让电机静止 |
| `FOC ALIGN` | 转子对齐；约 1 秒，会锁定转子 |
| `FOC OPEN <Hz> [A]` | 开环，电频率 0.1~500 Hz，电流 0.05~限流值；电流省略时默认 0.5 A。运行在 OPEN 时重复此命令可只更新频率/电流 |
| `FOC TORQUE <A>` | 力矩/电流闭环，电流 ±限流值。运行在 TORQUE 时重复此命令可实时更新 Iq |
| `FOC SPEED <rpm>` | 速度闭环，机械转速 ±3000 rpm。运行在 SPEED 时重复此命令可实时更新目标转速 |
| `FOC POS <deg>` | 位置闭环，允许 ±36000°。运行在 POS 时重复此命令可实时更新目标角度 |
| `FOC STOP` | 停止输出，保持校准和对齐状态 |
| `FOC DIR 1` / `FOC DIR -1` | 编码器方向 |
| `FOC PP <1-32>` | 电机极对数 |
| `FOC LIMIT <A>` | 设置软件限流，0.05~3.0 A；运行时可调 |
| `FOC VBUS <V>` | 设置母线电压，6~30 V；运行时不能修改，需先 STOP |
| `FOC OFFSET <deg>` | 手动设置电角度偏置；一般让 ALIGN 自动完成 |

### 4.2 推荐调试顺序

```text
FOC STOP
FOC STATUS
FOC CAL
FOC ALIGN
FOC TORQUE 0.2
FOC SPEED 100
FOC POS 90
FOC STOP
```

第一次只建议：

```text
FOC STOP
FOC STATUS
FOC CAL
FOC ALIGN
FOC OPEN 5 0.3
FOC STOP
```

然后逐步增加到 `FOC TORQUE 0.5`、`FOC SPEED 100`。

### 4.3 接线方向检查

1. 先不接电机，只上电，确认 `FOC STATUS` 能读到 `ENC=OK`。
2. 用手缓慢转动电机轴，观察 `POS` 是否连续变化。
3. 如果转动时 `POS` 减小，而你想让它增大，可以执行 `FOC DIR -1`，然后重新 `FOC ALIGN`。
4. 如果电机转向反了，也可以直接对调电机任意两相线。

### 4.4 手机示波器上位机

工程附带 Android 上位机 `FocScope`，APK 为 [FocScope-1.1-debug.apk](../release/FocScope-1.1-debug.apk)，详细使用说明见 [FOC_ANDROID_SCOPE_README.md](FOC_ANDROID_SCOPE_README.md)。

- 手机先与 `JDY-31-SPP` 配对，再打开 App 连接；连接后自动发送 `FOC STREAM 100` 和 `FOC STATUS`。
- App 实时显示转速、位置、电角度、Id/Iq、三相电流、Vd/Vq、PWM 占空比、母线电压、目标值和 Kt 估算力矩；实时示波器支持 5 s/10 s 窗口、暂停、清空和 7 组通道。
- 新增“回放”页：缓存 60000 点，可左右拖动查看历史，可选 500 / 1000 / 2000 / 5000 / 10000 / 20000 / 50000 点显示窗口；“回到最新”重新跟随实时数据。
- 控制页支持 STOP、CAL、ALIGN、OPEN、TORQUE、SPEED、POS；运行中重复“启动/更新”即可实时更新目标，极对数/方向/母线电压/角度偏移仍需先 STOP。设置页可改这些参数、遥测速率、VOFA 输出频率和 Kt。
- USART1 的 VOFA+ 输出可在设置页用 `FOC VOFA <0-1000>` 开关/调频；默认 1000 Hz，2 Mbit/s，8N1。蓝牙控制与 USART1 波形互不干扰。
- 断开连接前 App 会先发 `FOC STOP` 和 `FOC STREAM 0`，避免手机离开后电机继续运行。

---

## 5. 第一次调试流程

### 5.1 上电前

- 电机固定好，联轴器/负载留出安全空间。
- 电机三相与驱动板 `U/V/W` 对应接好，不能短路。
- 编码器线不要接错，尤其是 3.3 V 和 GND。
- 先只接 USB/串口，不接电机电源，检查 `FOC STATUS`，确认 `ENC=OK`。
- 然后接通电机母线电源（首次建议使用限流 1~2 A 的电源），但不要发运行命令。
- 正式做 `FOC CAL` 时，电流采样放大器应已在正常供电状态下；不要在没有电机母线电源时把启动自动校准的结果当作最终结果。

### 5.2 校准

发送：

```text
FOC CAL
```

此时电机应保持不动，程序关闭功率输出，只采集电流零点。等待返回 `OK CAL`。

> 校准期间不要用手转动电机，也不要有外部电流注入到采样电阻。程序启动时会自动做一次校准；如果上电顺序不是“先控制板、后电机电源”，请在电机电源稳定后手动再执行一次 `FOC CAL`。

### 5.3 对齐

发送：

```text
FOC ALIGN
```

转子会转到电角度 0 的位置并保持约 1 秒，然后自动停止。若返回 `ERR ENCODER`，检查编码器接线和 `FOC STATUS` 中的 `ENC`。

### 5.4 开环

```text
FOC OPEN 5 0.3
```

从 5 Hz 电频率、0.3 A 开始，观察电机是否平稳转动、`POS` 是否变化。逐渐增加频率，例如 `FOC OPEN 10 0.5`。

### 5.5 力矩闭环

```text
FOC TORQUE 0.2
```

观察 `IQ` 是否跟随 `IREF`。如果电机堵转或电流异常，立即 `FOC STOP`。

### 5.6 速度闭环

```text
FOC SPEED 100
```

从 100 rpm 开始。若抖动，先减小 `FOC LIMIT`，或降低速度环 PI 参数（见第 7 节）。

### 5.7 位置闭环

```text
FOC POS 90
```

观察 `POS` 是否稳定到 90°。位置环是 P 控制，输出速度给定，再由速度环跟踪。

---

## 6. 参数说明

参数集中在 `firmware/Core/Inc/foc_config.h`：

| 参数 | 默认值 | 说明 |
|---|---:|---|
| `FOC_PWM_FREQ_HZ` | 20000 | PWM/电流环频率 |
| `FOC_OUTER_DIVIDER` | 20 | 速度/位置外环分频，20 kHz / 20 = 1 kHz |
| `FOC_ADC_TRIGGER_CCR` | 3840 | CH4 触发比较值 |
| `FOC_TIM_ARR` | 4199 | TIM1 自动重装值（20 kHz） |
| `FOC_SHUNT_OHM` | 0.01 | 低边采样电阻 |
| `FOC_OPAMP_GAIN` | 50.0 | 电流放大器增益 |
| `FOC_ADC_VREF` | 3.3 | ADC 参考电压 |
| `FOC_CURRENT_SIGN` | -1 | 电流方向；如果电流反馈符号相反，改成 `1` |
| `FOC_CURRENT_LIMIT_DEFAULT_A` | 2.0 | 上电默认软件限流 |
| `FOC_CURRENT_LIMIT_MAX_A` | 3.0 | 用户可设置的限流上限 |
| `FOC_POLE_PAIRS_DEFAULT` | 7 | 默认极对数（需按电机修改） |
| `FOC_VBUS_DEFAULT_V` | 12.0 | 默认母线电压 |
| `FOC_VBUS_MIN_V` / `FOC_VBUS_MAX_V` | 6 / 30 | 母线电压设置范围 |
| `FOC_DUTY_MAX` | 0.85 | 最大占空比，保证低边采样窗口 |
| `FOC_DUTY_MIN` | 0.02 | 最小占空比 |
| `FOC_CURRENT_KP` | 0.5 | dq 电流 PI 比例 |
| `FOC_CURRENT_KI` | 100.0 | dq 电流 PI 积分 |
| `FOC_VOLTAGE_LIMIT_RATIO` | 0.40 | dq 电压矢量限幅（相对 Vbus） |
| `FOC_SPEED_KP` | 0.002 | 速度环 PI 比例（A/rpm） |
| `FOC_SPEED_KI` | 0.02 | 速度环 PI 积分（A/(rpm·s)） |
| `FOC_SPEED_REF_MAX_RPM` | 3000 | 速度给定上限 |
| `FOC_SPEED_FILTER` | 0.10 | 速度反馈一阶滤波系数 |
| `FOC_POS_KP` | 2.0 | 位置环 P，输出 rpm/° |
| `FOC_POS_SPEED_LIMIT_RPM` | 300 | 位置环速度限幅 |
| `FOC_ALIGN_CURRENT_A` | 0.8 | 对齐电流 |
| `FOC_ALIGN_TIME_S` | 1.0 | 对齐时间（秒） |
| `FOC_OPEN_MAX_HZ` | 500 | 开环电频率上限 |
| `FOC_OPEN_CURRENT_MIN_A` | 0.05 | 开环最小电流 |
| `FOC_ENC_ERROR_LIMIT` | 100 | 编码器连续异常次数上限（20 kHz 下约 5 ms） |
| `FOC_TELEMETRY_MAX_HZ` | 200 | USART2 V2 遥测上限，见 `foc_telemetry.h` |
| `VOFA_MAX_HZ` | 1000 | USART1 VOFA+ 输出上限，见 `vofa.h` |

---

## 7. 调参建议

### 7.1 电流环

先保证电流采样正确，再调电流环：

1. 用 `FOC TORQUE 0.2`，观察 `IQ` 是否跟随 `IREF`，`ID` 是否接近 0。
2. 若电流响应慢，可适当增大 `FOC_CURRENT_KP`。
3. 若电流高频振荡、啸叫，先减小 `FOC_CURRENT_KI`，再减小 `FOC_CURRENT_KP`。
4. 调参时保持 `FOC LIMIT` 较小（例如 1 A），避免过热。

### 7.2 速度环

1. 先让电流环稳定。
2. `FOC SPEED 100`，观察 `RPM` 是否稳定。
3. 振荡时先减小 `FOC_SPEED_KP` 或 `FOC_SPEED_KI`。
4. 负载较大时，可以适当增加 `FOC_SPEED_KI`；不要一次改太多。

### 7.3 位置环

1. 先让速度环稳定。
2. `FOC POS 90`，看是否稳定到目标。
3. 振荡可减小 `FOC_POSITION_KP`；响应慢可增大。

> 本工程默认参数面向空载/轻载学习调试；换电机后需要重新整定。默认 7 对极只是为了能直接跑起来，务必按自己的电机修改 `FOC PP`。

---

## 8. 常见问题

### 8.1 `ENC=ERR`

- 检查 PB6/PB7/PB9 是否接对。
- 检查 MT6701 是否 3.3 V 供电。
- 板载 R15 不应焊接（SSI 模式）。
- 用示波器看 CLK/DO 波形；如果 CRC 持续错误，程序会报告编码器故障。
- `FOC STATUS` 中的 `MG` 是磁场状态：`0` 正常，`1` 磁场过强，`2` 磁场过弱；`0x4` 表示旋钮被按下，`0x8` 表示超速（若按位解析）。

### 8.2 电机不转、抖动或电流很大

- 先 `FOC STOP`。
- 检查电机三相是否接对、`FOC PP` 是否设置正确。
- 检查电流采样符号；如果 `IQ` 与 `IREF` 方向相反，把 `FOC_CURRENT_SIGN` 改成 `1` 后重新编译，或检查电流采样接线。
- 确认已经执行过 `FOC CAL` 和 `FOC ALIGN`。
- 如果电机没有编码器/编码器异常，只能使用 `FOC OPEN`。

### 8.3 速度控制反方向

- 用 `FOC DIR -1` 并重新 `FOC ALIGN`。
- 或者交换电机任意两相线。

### 8.4 感觉电流环有啸叫

- 减小 `FOC_CURRENT_KP` 或 `FOC_CURRENT_KI`。
- 检查电流采样是否受到开关噪声干扰；功率地与 MCU 地连接是否良好。

### 8.5 `ERR BUSY`

当前正在运行另一种模式。先发 `FOC STOP` 再切换模式；如果只是要修改当前模式的目标，重复发同一条启动命令即可（OPEN / TORQUE / SPEED / POS 均支持运行中更新）。极对数、方向、母线电压和角度偏置仍需先 STOP。

### 8.6 `ERR CALIBRATE` / `ERR ALIGN`

- `ERR CALIBRATE`：先发 `FOC CAL`。
- `ERR ALIGN`：先发 `FOC ALIGN`。

### 8.7 上电后 LED 状态

- LED1（PB1）和 LED2（PC5）为低电平点亮，默认上电熄灭。
- FOC 程序不会自动用 LED 指示模式；需要检查控制状态时请使用串口 `FOC STATUS`。LED 仍可通过原有 `LED1ON`/`LED2ON` 等命令单独测试，详见《JDY31_LED_README.md》。

---

## 9. 编译和烧录

1. 用 Keil MDK 打开：
   - `firmware/MDK-ARM/foc 01.uvprojx`
2. 选择 STM32F407VET6，使用 CMSIS-DAP/J-Link/ST-Link 通过 SWD 下载（PA13/PA14）。
3. 编译选项已使用 ARMCC V5.06、FPU2、C99。当前版本编译结果为 0 Errors、0 Warnings（以实际机器上重新编译为准）。
4. 生成的文件：
   - `firmware/MDK-ARM/foc 01/foc 01.axf`
   - `firmware/MDK-ARM/foc 01/foc 01.hex`
5. 下载后串口应能响应 `FOC STATUS`。

### 重新用 CubeMX 生成时

- `firmware/foc 01.ioc` 中已经配置 TIM1、ADC1、GPIO、USART1、USART2 和时钟。
- 用户代码放在 `USER CODE` 区域，CubeMX 会保留。
- 如果重新生成后 Keil 的 `Application/User/FOC` 组丢失，请手动把以下文件加回工程：
  - `firmware/Core/Src/foc.c`
  - `firmware/Core/Src/foc_cli.c`
  - `firmware/Core/Src/foc_telemetry.c`
  - `firmware/Core/Src/uart_tx.c`
  - `firmware/Core/Src/vofa.c`
  - `firmware/Core/Src/mt6701.c`
- 生成后确认 TIM1 CH4 的 CCR 仍为 3840、TRGO 仍为 OC4REF，ADC 触发仍为 T1_TRGO 下降沿。程序在 `FOC_Init()` 里也会把 CCR4 重新设为 3840，但 CubeMX 配置应保持一致。
- 不要把 CubeMX 生成的 `MX_ADC1_Init()`、`MX_TIM1_Init()` 删除；`foc.c` 依赖它们生成的 `hadc1`、`htim1`。

---

## 10. 参考资料

- MT6701CT-STD-R 数据手册：请从传感器厂商或供应商处获取（本仓库不重新分发第三方数据手册）。
- MT6701 寄存器与 SSI 时序：数据手册第 24~26 页，SSI 帧为 14 位角度 + 4 位状态 + 6 位 CRC，CRC 多项式 X⁶ + X + 1。
- 原始接线原理图：[SCH_Schematic1_2026-12-12.pdf](../hardware/schematic/SCH_Schematic1_2026-12-12.pdf)
- JDY-31 蓝牙 LED/串口命令说明：[JDY31_LED_README.md](JDY31_LED_README.md)
- Android 示波器上位机说明：[FOC_ANDROID_SCOPE_README.md](FOC_ANDROID_SCOPE_README.md)
