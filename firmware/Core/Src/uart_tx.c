/**
  ******************************************************************************
  * @file    uart_tx.c
  * @brief   Interrupt-driven UART transmit ring buffer.
  ******************************************************************************
  */
#include "uart_tx.h"

#include <string.h>

static UartTxChannel *s_channels[UART_TX_MAX_CHANNELS];

static void uart_tx_kick(UartTxChannel *channel)
{
  uint32_t primask;
  uint16_t chunk;

  if ((channel == NULL) || (channel->huart == NULL) || (channel->buffer == NULL))
  {
    return;
  }

  primask = __get_PRIMASK();
  __disable_irq();

  if ((channel->sending == 0U) && (channel->head != channel->tail))
  {
    if (channel->head > channel->tail)
    {
      chunk = (uint16_t)(channel->head - channel->tail);
    }
    else
    {
      chunk = (uint16_t)(channel->size - channel->tail);
    }

    channel->sending = 1U;
    channel->tx_len = chunk;
    if (HAL_UART_Transmit_IT(channel->huart, &channel->buffer[channel->tail],
                             chunk) != HAL_OK)
    {
      channel->sending = 0U;
    }
  }

  __set_PRIMASK(primask);
}

void UART_TX_Init(UartTxChannel *channel, UART_HandleTypeDef *huart,
                  uint8_t *buffer, uint16_t size)
{
  uint8_t i;

  if ((channel == NULL) || (huart == NULL) || (buffer == NULL) || (size < 2U))
  {
    return;
  }

  channel->huart = huart;
  channel->buffer = buffer;
  channel->size = size;
  channel->head = 0U;
  channel->tail = 0U;
  channel->tx_len = 0U;
  channel->sending = 0U;

  for (i = 0U; i < UART_TX_MAX_CHANNELS; i++)
  {
    if (s_channels[i] == channel)
    {
      return;
    }
    if (s_channels[i] == NULL)
    {
      s_channels[i] = channel;
      return;
    }
  }
}

uint16_t UART_TX_Free(const UartTxChannel *channel)
{
  uint16_t head;
  uint16_t tail;
  uint16_t used;

  if ((channel == NULL) || (channel->size < 2U))
  {
    return 0U;
  }

  head = channel->head;
  tail = channel->tail;
  if (head >= tail)
  {
    used = (uint16_t)(head - tail);
  }
  else
  {
    used = (uint16_t)(channel->size - tail + head);
  }
  return (uint16_t)(channel->size - 1U - used);
}

uint8_t UART_TX_TrySend(UartTxChannel *channel, const uint8_t *data,
                        uint16_t length)
{
  uint16_t head;
  uint16_t first;
  uint16_t second;

  if ((channel == NULL) || (data == NULL) || (length == 0U))
  {
    return 0U;
  }
  if (length > UART_TX_Free(channel))
  {
    return 0U;
  }

  head = channel->head;
  first = (uint16_t)(channel->size - head);
  if (first > length)
  {
    first = length;
  }
  second = (uint16_t)(length - first);

  memcpy(&channel->buffer[head], data, first);
  if (second > 0U)
  {
    memcpy(channel->buffer, data + first, second);
  }

  channel->head = (uint16_t)((head + length) % channel->size);
  uart_tx_kick(channel);
  return 1U;
}

uint8_t UART_TX_SendWait(UartTxChannel *channel, const uint8_t *data,
                         uint16_t length, uint32_t timeout_ms)
{
  uint32_t start;
  uint16_t chunk;
  uint16_t free_bytes;

  if ((channel == NULL) || (data == NULL) || (length == 0U))
  {
    return 0U;
  }

  start = HAL_GetTick();
  while (length > 0U)
  {
    free_bytes = UART_TX_Free(channel);
    chunk = (length < free_bytes) ? length : free_bytes;
    if (chunk > 0U)
    {
      if (UART_TX_TrySend(channel, data, chunk) == 0U)
      {
        return 0U;
      }
      data += chunk;
      length = (uint16_t)(length - chunk);
    }
    else
    {
      if ((uint32_t)(HAL_GetTick() - start) >= timeout_ms)
      {
        return 0U;
      }
      UART_TX_Task(channel);
      HAL_Delay(1U);
    }
  }
  return 1U;
}

void UART_TX_Task(UartTxChannel *channel)
{
  uart_tx_kick(channel);
}

void UART_TX_Complete(UART_HandleTypeDef *huart)
{
  uint8_t i;
  UartTxChannel *channel;

  for (i = 0U; i < UART_TX_MAX_CHANNELS; i++)
  {
    channel = s_channels[i];
    if ((channel != NULL) && (channel->huart == huart) &&
        (channel->sending != 0U))
    {
      channel->tail = (uint16_t)((channel->tail + channel->tx_len) % channel->size);
      channel->sending = 0U;
      channel->tx_len = 0U;
      uart_tx_kick(channel);
    }
  }
}

void UART_TX_Error(UART_HandleTypeDef *huart)
{
  uint8_t i;
  UartTxChannel *channel;

  for (i = 0U; i < UART_TX_MAX_CHANNELS; i++)
  {
    channel = s_channels[i];
    if ((channel != NULL) && (channel->huart == huart) &&
        (channel->sending != 0U) &&
        (huart->gState == HAL_UART_STATE_READY))
    {
      /* HAL aborted the transfer; drop the current contiguous segment. */
      channel->tail = (uint16_t)((channel->tail + channel->tx_len) % channel->size);
      channel->sending = 0U;
      channel->tx_len = 0U;
      uart_tx_kick(channel);
    }
  }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  UART_TX_Complete(huart);
}
