# 第三方组件与许可说明

本仓库中由项目作者编写的 STM32 FOC 应用代码、Android 上位机应用代码和硬件设计文件采用 **GPL-3.0-only** 发布。下列第三方文件保留其原作者的版权和许可，不因本仓库而重新授权。

| 组件 | 位置 | 许可 | 说明 |
|---|---|---|---|
| STM32F4 HAL Driver | `firmware/Drivers/STM32F4xx_HAL_Driver/` | BSD-3-Clause | 见该目录的 `LICENSE.txt`；如果脱离 ST 软件包单独分发，按 BSD-3-Clause 条款 |
| CMSIS | `firmware/Drivers/CMSIS/` | Apache-2.0 | 见 `firmware/Drivers/CMSIS/LICENSE.txt`；包含 Arm CMSIS 组件、设备和外设头文件 |
| CMSIS Device ST | `firmware/Drivers/CMSIS/Device/ST/STM32F4xx/` | Apache-2.0 | 见该目录的 `LICENSE.txt` |
| STM32CubeF4 软件包条款 | `firmware/STM32Cube_FW_F4_Package_License.md` | 见文件内容 | STM32CubeF4 V1.28.3 的 Package License 参考文本 |
| STM32CubeMX 生成代码 | `firmware/Core/`、`firmware/MDK-ARM/` 中带 ST 版权头的文件 | 保留原始 ST 许可 | 例如 `main.c`、`adc.c`、`tim.c`、`usart.c`、`gpio.c`、`stm32f4xx_it.c`、`system_stm32f4xx.c`、启动文件和 `Drivers/` 下的第三方代码；不因本仓库而改为 GPL |
| Gradle Wrapper | `android/FocScope/gradle/`、`android/FocScope/gradlew*` | Apache-2.0 | Gradle Wrapper 的版权归 Gradle, Inc.；仅作为构建工具随工程分发 |
| 应用运行依赖 | 无 | — | Android 应用只使用 Android SDK API，没有打包第三方运行时库 |

## 说明

- 根目录 `LICENSE` 对应项目作者原创部分的 GPL-3.0-only 文本。
- `firmware/Drivers/` 和 STM32CubeMX 生成文件中的上游许可与 GPL 条款并行存在；再分发时应保留文件中原有的版权头、许可证文件和本说明。
- `hardware/` 中的原理图、PCB、BOM 和 Gerber 由项目作者提供；其中涉及的芯片/连接器本身、其数据手册和商标不包含在本项目的版权许可中。
- 本项目不包含第三方数据手册、蓝牙模块手册或厂商 SDK 的 PDF 文件；文档中的链接仅用于说明来源。
