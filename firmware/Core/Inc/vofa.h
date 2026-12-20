/**
  ******************************************************************************
  * @file    vofa.h
  * @brief   VOFA+ JustFloat waveform output on USART1 (PA9/PA10).
  *
  * Frame: 16 little-endian float32 channels followed by the JustFloat tail
  * 00 00 80 7F.  Default rate is 1000 Hz at 2 Mbit/s, 8N1.
  ******************************************************************************
  */
#ifndef __VOFA_H
#define __VOFA_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "main.h"
#include "usart.h"

#define VOFA_CHANNEL_COUNT      16U
#define VOFA_MAX_HZ             1000U

/** @brief Bind USART1 and start streaming at 1000 Hz. */
void VOFA_Init(UART_HandleTypeDef *huart);

/** @brief Set the stream rate; 0 stops the stream. Values above 1000 clamp. */
void VOFA_SetRate(uint16_t hz);

/** @brief Current stream rate in Hz (0 = off). */
uint16_t VOFA_GetRate(void);

/** @brief Send one JustFloat frame when due; call from the main loop. */
void VOFA_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* __VOFA_H */
