/**
  ******************************************************************************
  * @file    jdy31_led.h
  * @brief   JDY-31 Bluetooth SPP module on USART2 -> two onboard LED control.
  *
  * Wiring:
  *   JDY-31 TXD -> STM32 PA3 (USART2_RX)
  *   JDY-31 RXD -> STM32 PA2 (USART2_TX)
  *
  * Onboard LEDs (see schematic):
  *   LED1: +3.3V -> R5 1k -> LED -> PB1   (active low)
  *   LED2: +3.3V -> R4 1k -> LED -> PC5   (active low)
  *
  * UART2: 115200 baud, 8 data bits, no parity, 1 stop bit.
  * JDY-31 factory default is 9600; set the module to 115200 with AT+BAUD8.
  ******************************************************************************
  */
#ifndef __JDY31_LED_H
#define __JDY31_LED_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "usart.h"

/**
  * @brief 1 = LED is on when the MCU pin is low (onboard LED wiring).
  *        0 = LED is on when the pin is high (external LED to GND).
  */
#define JDY31_LED_ACTIVE_LOW       1U

/* Longest ASCII command line accepted (excluding CR/LF). */
#define JDY31_CMD_MAX_LEN          48U

/**
  * @brief Initialise both LEDs and bind the module to the UART handle.
  * @param huart UART handle (normally &huart2).
  */
void JDY31_Init(UART_HandleTypeDef *huart);

/**
  * @brief Send an ASCII string back through the JDY-31 link.
  * @param text NUL-terminated text. Uses the interrupt-driven TX ring and waits
  *             up to 500 ms if the ring is temporarily full.
  */
void JDY31_SendText(const char *text);

/**
  * @brief Send raw bytes (for example a binary telemetry frame) through the link.
  * @param data Pointer to the bytes to send.
  * @param length Number of bytes, 1..65535. Uses the interrupt-driven TX ring
  *               and waits up to 500 ms if the ring is temporarily full.
  * @note Call only from the main loop; it must not be called from an ISR.
  */
void JDY31_SendBytes(const uint8_t *data, uint16_t length);

/**
  * @brief Queue raw bytes without waiting for TX ring space.
  * @return 1 if the complete frame was queued, 0 if it was dropped.
  * @note Intended for telemetry; call only from the main loop.
  */
uint8_t JDY31_TrySendBytes(const uint8_t *data, uint16_t length);

/**
  * @brief Process received UART bytes and LED blink timing.
  *        Call continuously from the main loop.
  */
void JDY31_Poll(void);

/**
  * @brief Set LED1 directly; stops any active blink on LED1.
  * @param on 0 = off, non-zero = on.
  */
void JDY31_SetLed1(uint8_t on);

/**
  * @brief Set LED2 directly; stops any active blink on LED2.
  * @param on 0 = off, non-zero = on.
  */
void JDY31_SetLed2(uint8_t on);

/**
  * @brief Return the current logical LED1 state (1 = on, 0 = off).
  */
uint8_t JDY31_GetLed1State(void);

/**
  * @brief Return the current logical LED2 state (1 = on, 0 = off).
  */
uint8_t JDY31_GetLed2State(void);

#ifdef __cplusplus
}
#endif

#endif /* __JDY31_LED_H */
