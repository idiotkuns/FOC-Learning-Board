# 硬件设计资料

STM32F407VET6 + MT6701 + DRV8300D 三相 FOC 驱动板，默认 12 V 电机母线。资料包括：

- [原理图 PDF](schematic/SCH_Schematic1_2026-12-12.pdf)
- [Gerber 压缩包](pcb/gerber.zip)
- [BOM 表](pcb/BOM.xlsx)
- [EasyEDA Pro 可编辑工程](easyeda/STM32F407VET6-FOC-DriverBoard.epro2)

EasyEDA Pro 工程是原理图和 PCB 的源文件；PDF 和 Gerber 是便于查看和生产的导出文件。制造前请根据实际电机、电流和采购情况重新核对 BOM 与 Gerber，不要直接用于未经确认的量产或高压场景。

## 使用注意

- 本板默认电机母线为 12 V；如果使用其他电压，请同步修改固件 `FOC VBUS` 设置并确认功率器件余量。
- 板上没有 USB-UART 桥；USART1（PA9/PA10）需要外接 3.3 V USB-TTL。
- 电流采样为低边采样，默认 10 mΩ 采样电阻和 50 倍放大，采样范围有限，请按实际硬件核对量程。
- 硬件未经本仓库作者的生产验证；首次上电使用限流电源并确认接线无误。

## 许可

本目录中的硬件设计文件采用 **GPL-3.0-only**。EasyEDA Pro 的工程文件、Gerber 和 BOM 都可以在 GPL-3.0 条款下再分发和修改。第三方芯片/器件本身不包含在本许可证授权范围内；相关数据手册和软件库的许可请参阅其各自的权利声明。
