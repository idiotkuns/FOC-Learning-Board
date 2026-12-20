# JDY-31 蓝牙串口 LED 控制（USART2）

在 STM32F407VET6 开发板工程 `foc 01` 上，用 STM32CubeMX 配置 **USART2**、**PB1** 和 **PC5**，并加入 JDY-31 SPP 透传命令解析模块。手机通过蓝牙串口发送 ASCII 命令即可控制板载双 LED。

> 本工程现已加入 MT6701 编码器和 FOC 控制（开环、力矩/速度/位置闭环）。FOC 硬件参数、接线、串口命令和调试步骤请见：[FOC_MT6701_README.md](FOC_MT6701_README.md)。手机示波器和参数上位机请见：[FOC_ANDROID_SCOPE_README.md](FOC_ANDROID_SCOPE_README.md)。

## 1. 硬件连接

### JDY-31 与 USART2 排针

| JDY-31 引脚 | 连接到 | 说明 |
|---|---|---|
| VCC | USART2 排针 pin 2（+3.3V） | JDY-31 工作电压 1.8~3.6V，推荐 3.3V |
| GND | USART2 排针 pin 3（GND） | 共地 |
| TXD | USART2 排针 pin 4（PA3 / USART2_RX） | 模块发送接 MCU 接收 |
| RXD | USART2 排针 pin 5（PA2 / USART2_TX） | 模块接收接 MCU 发送 |
| STATE、EN | 可悬空 | EN 高电平使能；一般模块已有上拉 |

USART2 排针 pin 1、pin 6 在原理图上为 NC。

### 板载 LED

原理图上有两个可直接由 MCU 控制的板载 LED，均为 **低电平点亮**：

| 名称 | MCU 引脚 | 原理图连接 |
|---|---|---|
| LED1 | PB1 | +3.3V → R5 1kΩ → LED → PB1 |
| LED2 | PC5 | +3.3V → R4 1kΩ → LED → PC5 |

因此代码中 `JDY31_LED_ACTIVE_LOW` 默认为 `1`：

- 输出低电平：LED 亮
- 输出高电平：LED 灭
- CubeMX 初始化将两脚置高，上电默认熄灭

POWER LED 和 FOC LED 是电源指示支路，不接 MCU，不能用软件控制。本方案不需要外接 LED。

## 2. STM32CubeMX 配置

配置文件：[foc 01.ioc](<../firmware/foc 01.ioc>)

已配置：

- **USART2**：Asynchronous，**115200 baud，8 数据位，无校验，1 停止位**，无硬件流控。
  - PA2 = USART2_TX
  - PA3 = USART2_RX
- **PB1**：GPIO_Output，用户标签 `LED1`，推挽输出、初始高电平。
- **PC5**：GPIO_Output，用户标签 `LED2`，推挽输出、初始高电平。
- 工具链：MDK-ARM，工程位于 `firmware/MDK-ARM/foc 01.uvprojx`。

重新生成方法：在 CubeMX 中打开 `firmware/foc 01.ioc`，执行 **Generate Code**。当前配置已保留 `main.c` 中的 `USER CODE` 内容和 Keil 中的 `Application/User/JDY31` 文件组（已实际重新生成验证）。

## 3. 代码结构

| 文件 | 作用 |
|---|---|
| `firmware/Core/Inc/jdy31_led.h` | 模块接口、LED 极性宏、命令长度定义 |
| `firmware/Core/Src/jdy31_led.c` | UART2 非阻塞接收、ASCII 命令解析、回复、闪烁定时 |
| `firmware/Core/Src/main.c` | 初始化后调用 `JDY31_Init(&huart2)`，主循环调用 `JDY31_Poll()` |
| `firmware/Core/Src/usart.c` | CubeMX 生成的 USART2 初始化（115200 8N1） |
| `firmware/Core/Src/gpio.c` | CubeMX 生成的 PB1/PC5 两个 LED 输出初始化 |

对外接口：

```c
void JDY31_Init(UART_HandleTypeDef *huart);
void JDY31_Poll(void);
void JDY31_SetLed1(uint8_t on);
void JDY31_SetLed2(uint8_t on);
uint8_t JDY31_GetLed1State(void);
uint8_t JDY31_GetLed2State(void);
```

接收采用中断接收 + 环形缓冲区，主循环中由 `JDY31_Poll()` 取出并解析；闪烁使用 `HAL_GetTick()`，不占用延时循环。回复通过 `UART_TX_SendWait()` 进入非阻塞发送环形缓冲区，不会因长回复阻塞主循环。

## 4. 蓝牙串口命令

命令大小写不敏感，命令中的空格可以省略，例如 `LED1 ON` 与 `LED1ON` 等价。命令必须以 **CR、LF 或 CRLF** 结束，即串口工具需要勾选“发送新行/回车换行”。

| 命令 | 作用 | 回复示例 |
|---|---|---|
| `LED1ON` / `LED1 ON` | 点亮 LED1（PB1） | `OK LED1 ON` |
| `LED1OFF` / `LED1 OFF` | 熄灭 LED1 | `OK LED1 OFF` |
| `LED1TOGGLE` / `LED1 TOGGLE` | 翻转 LED1 | `OK LED1 ON` / `OK LED1 OFF` |
| `LED2ON` / `LED2 ON` | 点亮 LED2（PC5） | `OK LED2 ON` |
| `LED2OFF` / `LED2 OFF` | 熄灭 LED2 | `OK LED2 OFF` |
| `LED2TOGGLE` / `LED2 TOGGLE` | 翻转 LED2 | `OK LED2 ON` / `OK LED2 OFF` |
| `LED1BLINK 500` | LED1 每 500ms 翻转；参数范围 20~60000ms | `OK LED1 BLINK 500` |
| `LED2BLINK 500` | LED2 每 500ms 翻转 | `OK LED2 BLINK 500` |
| `LEDON` / `LEDOFF` / `LEDTOGGLE` | 同时控制两个 LED | `OK LED1 ON LED2 ON` 等 |
| `LEDBLINK 500` | 两个 LED 同时每 500ms 翻转 | `OK LED1 BLINK 500 LED2 BLINK 500` |
| `LED1` / `LED2` | 查询单个 LED 状态 | `STATE LED1=ON BLINK=0` |
| `STATUS` 或 `LED` | 查询两个 LED 状态 | `STATE LED1=ON BLINK=0 LED2=OFF BLINK=0` |
| `?` 或 `HELP` | 帮助 | 命令列表 |

`LED1BLINK 0`、`LED2BLINK 0` 或 `LEDBLINK 0` 用于停止对应 LED 的闪烁并保持当前状态。

错误回复：`ERR UNKNOWN`（未知命令）、`ERR ARG`（参数/命令格式错误）、`ERR LONG`（命令行超过 47 字节）。

### 模块波特率设置（重要）

本工程 USART2 已设置为 **115200 8N1**，而 JDY-31 出厂默认是 **9600**。首次使用时需要先把模块改为 115200：

1. 用 USB-TTL 串口模块（3.3V 电平）连接 JDY-31：USB-TTL 的 RXD 接 JDY-31 TXD，TXD 接 JDY-31 RXD，VCC 接 3.3V，GND 共地。
2. 电脑串口工具选择 **9600 8N1**，并勾选“发送新行 / Both NL & CR”。
3. 发送 `AT+BAUD8`（8 表示 115200），模块应答 `OK`；发送 `AT+BAUD` 可查询，115200 对应编号 8。
4. 模块断电重新上电后仍保持 115200，之后手机和 STM32 通信都使用 115200。

如果模块已经被配置为 115200，可跳过本节。

### 手机测试步骤

1. 烧录程序并给板子上电，JDY-31 与 USART2 排针按上表连接。
2. Android 手机打开蓝牙，搜索 **JDY-31-SPP**，默认配对码 **1234**。
3. 用任意蓝牙串口 App 连接，选择 **115200 8N1**，打开“发送新行”。
4. 依次发送 `led1on`、`led2on`、`led1off`、`led2off`、`led1blink 500`、`status`，观察 PB1 和 PC5 对应的两个板载 LED。

JDY-31 模块默认波特率 9600（本工程需改为 115200）、名称 `JDY-31-SPP`、配对码 1234；模块不支持 Apple 设备连接，请使用 Android 手机或 Windows 蓝牙串口。以上默认值及 `AT+BAUD8` 设置方法参考 [SunFounder JDY-31 模块说明](https://docs.sunfounder.com/projects/umsk/en/latest/01_components_basic/36-component_jdy31.html) / [配置教程](https://docs.sunfounder.com/projects/umsk/en/latest/02_arduino/uno_lesson36_bluetooth.html)。

## 5. 编译与烧录

- Keil 工程：`firmware/MDK-ARM/foc 01.uvprojx`
- 已用 ARM Compiler V5.06 update 5 编译通过：**0 Error(s), 0 Warning(s)**
- 输出文件：`firmware/MDK-ARM/foc 01/foc 01.axf`、`firmware/MDK-ARM/foc 01/foc 01.hex`

## 6. 调试检查

如果手机发命令没有反应，按顺序检查：

1. TX/RX 是否交叉：JDY-31 TXD → PA3，JDY-31 RXD → PA2。
2. JDY-31 VCC 是否为 3.3V，GND 是否共地。
3. 手机端是否勾选“发送新行”（命令需要 CR/LF）。
4. 模块是否被其他蓝牙设备占用；模块是否已从默认 9600 设置为 115200（`AT+BAUD8`），且手机端也是 115200。
5. 如果串口能返回 `OK ...` 但灯不亮，说明蓝牙和 USART2 链路已通，重点检查：是否烧录了最新固件；`LED1=PB1`、`LED2=PC5` 是否已在 CubeMX 中配置为 GPIO 输出；`JDY31_LED_ACTIVE_LOW` 是否为 `1`（板载 LED 低电平点亮）。
6. 如果完全收不到回复，再检查 JDY-31 是否已从默认 9600 改为 115200（`AT+BAUD8`），以及手机端串口 App 是否为 115200 8N1。
