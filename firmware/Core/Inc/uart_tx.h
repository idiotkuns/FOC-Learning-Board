/**
  ******************************************************************************
  * @file    uart_tx.h
  * @brief   Small interrupt-driven UART transmit ring buffer.
  *
  * One UART can have one producer (main loop) and one consumer (TX interrupt).
  * Frames are copied into a static ring; a full ring never blocks telemetry,
  * the caller can drop the frame.  ASCII replies may wait briefly for space.
  ******************************************************************************
  */
#ifndef __UART_TX_H
#define __UART_TX_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "main.h"

#ifndef UART_TX_MAX_CHANNELS
#define UART_TX_MAX_CHANNELS 2U
#endif

typedef struct
{
  UART_HandleTypeDef *huart;
  uint8_t *buffer;
  uint16_t size;
  volatile uint16_t head;
  volatile uint16_t tail;
  volatile uint16_t tx_len;
  volatile uint8_t sending;
} UartTxChannel;

/**
  * @brief Initialise a TX ring and register it for HAL TX callbacks.
  * @param channel Ring storage owned by the caller.
  * @param huart UART handle.
  * @param buffer Static ring buffer.
  * @param size Ring size in bytes (at least 2).
  */
void UART_TX_Init(UartTxChannel *channel, UART_HandleTypeDef *huart,
                  uint8_t *buffer, uint16_t size);

/** @brief Free bytes currently available in the ring. */
uint16_t UART_TX_Free(const UartTxChannel *channel);

/**
  * @brief Queue bytes without waiting.
  * @return 1 if all bytes were queued, 0 if the ring lacks space.
  */
uint8_t UART_TX_TrySend(UartTxChannel *channel, const uint8_t *data,
                        uint16_t length);

/**
  * @brief Queue bytes, waiting up to timeout_ms for ring space.
  * @return 1 on success, 0 on timeout.
  * @note Call only from the main loop.
  */
uint8_t UART_TX_SendWait(UartTxChannel *channel, const uint8_t *data,
                         uint16_t length, uint32_t timeout_ms);

/** @brief Restart transmission if data is pending (main-loop fallback). */
void UART_TX_Task(UartTxChannel *channel);

/** @brief HAL TX-complete dispatcher; called from the UART ISR. */
void UART_TX_Complete(UART_HandleTypeDef *huart);

/** @brief Recover a stalled TX ring after a UART error. */
void UART_TX_Error(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* __UART_TX_H */
