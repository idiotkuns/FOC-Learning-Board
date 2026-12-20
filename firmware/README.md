# STM32F407 FOC 固件

本目录包含 STM32F407VET6 + MT6701 FOC 学习工程的固件、CubeMX 配置和 Keil MDK 工程。

## 目录

- `Core/Inc`、`Core/Src`：FOC、MT6701、蓝牙命令解析、遥测帧、VOFA+ 输出和 CubeMX 生成的初始化代码
- `Drivers/`：STM32F4 HAL、CMSIS 和设备头文件（保留上游许可）
- `MDK-ARM/foc 01.uvprojx`：Keil MDK 工程
- `foc 01.ioc`：STM32CubeMX 配置
- `../release/foc_01-v1.1.hex`：预编译 HEX

## 编译

使用 Keil MDK 5 打开 `MDK-ARM/foc 01.uvprojx`，目标芯片为 STM32F407VET6，编译器为 ARMCC V5.06 update 5，开启 C99 和 FPU2。

当前已验证的编译结果为 0 Error(s)、0 Warning(s)。

如需用 STM32CubeMX 重新生成外设初始化代码，请先备份工程，并使用 `foc 01.ioc`。用户代码位于 `USER CODE` 区域；自定义 FOC、JDY-31 和 VOFA 文件如果被 CubeMX 从 Keil 工程中移除，需要重新加入 `Application/User/FOC` 文件组。详细说明见 [../docs/FOC_MT6701_README.md](../docs/FOC_MT6701_README.md)。

## 串口

- **USART2**：PA2(TX)/PA3(RX)，115200 8N1，接 JDY-31 SPP 蓝牙模块；支持 `FOC ...` ASCII 命令和 V2 遥测帧
- **USART1**：PA9(TX)/PA10(RX)，2000000 8N1，VOFA+ JustFloat 16 通道波形输出；板上无 USB-UART 桥，需要外接 3.3 V USB-TTL

## 许可

本目录中项目原创的 FOC/外设应用代码采用 GPL-3.0-only。`Drivers/`、ST STM32CubeMX 生成代码骨架和其他第三方文件保留其原始许可，详见 [../THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)。
