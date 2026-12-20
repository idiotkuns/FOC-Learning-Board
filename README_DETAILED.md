# STM32F407 + MT6701 FOC 学习工程

一套面向初学者的开源 FOC（磁场定向控制）软硬件学习工程：基于 **STM32F407VET6 + MT6701 磁编码器 + DRV8300D 三相驱动板**，包含 STM32 固件、Android 蓝牙示波器上位机，以及原理图、PCB、BOM 和 Gerber 制造资料。

> **安全提示**：本工程只有软件电流限幅，没有硬件过流保护。首次上电请使用带限流的电源，固定好电机，并先完成电流零漂校准和转子对齐。不要直接给大电流或高转速指令。

## 功能

- 20 kHz 中心对齐 PWM、20 kHz 电流环、1 kHz 速度/位置外环
- 三相低边电流采样、Clarke/Park 变换、dq 电流 PI、SVPWM
- MT6701 14 位磁编码器，SSI 模式，带 CRC 校验和异常保护
- 开环强拖、力矩/电流闭环、速度闭环、位置闭环
- `FOC CAL` 电流零漂校准、`FOC ALIGN` 转子对齐
- 运行中更新 OPEN/TORQUE/SPEED/POS 目标值，以及实时电流限流
- 通过 JDY-31 SPP 蓝牙发送 ASCII 命令和 47 字节 V2 遥测帧（最高 200 Hz）
- 通过 USART1（PA9/PA10）以 2 Mbit/s 输出 VOFA+ JustFloat 16 通道波形
- Android 上位机：实时示波器、60000 点可拖动历史回放、参数卡片、控制按钮和参数修改

## 仓库结构

```text
stm32f407-mt6701-foc/
├─ firmware/                  STM32F407 固件（Keil 工程 + CubeMX 配置）
│  ├─ Core/                   应用代码与 CubeMX 生成代码
│  ├─ Drivers/                ST HAL / CMSIS / 设备头文件
│  ├─ MDK-ARM/                Keil MDK 工程
│  └─ foc 01.ioc              STM32CubeMX 配置
├─ android/
│  ├─ FocScope/               Android 上位机源码
│  └─ tests/                  解析器主机测试
├─ hardware/
│  ├─ schematic/              原理图 PDF
│  ├─ pcb/                    Gerber、BOM
│  └─ easyeda/                EasyEDA Pro 工程
├─ docs/                      固件、手机上位机和蓝牙模块说明
├─ release/                   预编译 APK 和 HEX
├─ LICENSE                    GPL-3.0-only
└─ THIRD_PARTY_NOTICES.md     第三方组件许可说明
```

## 快速开始

1. **先读硬件资料**：[原理图](hardware/schematic/SCH_Schematic1_2026-12-12.pdf)、[BOM](hardware/pcb/BOM.xlsx)、[Gerber](hardware/pcb/gerber.zip)、[EasyEDA Pro 工程](hardware/easyeda/STM32F407VET6-FOC-DriverBoard.epro2)。
2. **烧录固件**：使用 [release/foc_01-v1.1.hex](release/foc_01-v1.1.hex)，或打开 [firmware/MDK-ARM/foc 01.uvprojx](<firmware/MDK-ARM/foc 01.uvprojx>) 自行编译。
3. **手机示波器**：安装 [release/FocScope-1.1-debug.apk](release/FocScope-1.1-debug.apk)，在手机系统蓝牙中配对 `JDY-31-SPP`，再在 App 内连接。
4. **PC VOFA+**：用 3.3 V USB-TTL 将 PA9(TX1) 和 GND 接到电脑，串口设置为 **2000000 8N1**，协议选择 JustFloat。

详细接线、命令、调试流程和协议请查看 [docs/README.md](docs/README.md)。

## 已验证与未验证

已验证：

- Keil MDK / ARMCC V5.06 update 5：0 Error(s)、0 Warning(s)
- Android Gradle 构建通过，APK 已通过 `apksigner` 和 `zipalign` 静态校验
- 解析器主机测试通过（58 项检查）

未验证：

- 没有 Android 真机或模拟器 UI 运行测试记录
- 没有电机/编码器硬件闭环实测记录；上机前请按文档从低电流、低转速开始调试

## 许可证

本项目原创的 STM32 FOC 应用代码、Android 上位机代码和硬件设计文件采用 **GPL-3.0-only** 发布，完整条款见 [LICENSE](LICENSE)。

第三方 STM32 HAL、CMSIS、设备头文件及 STM32CubeMX 生成的工程骨架保留其上游许可，不因本仓库而重新授权；详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
