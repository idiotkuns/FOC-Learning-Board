/**
  ******************************************************************************
  * @file    vofa.c
  * @brief   VOFA+ JustFloat output on USART1.
  ******************************************************************************
  */
#include "vofa.h"
#include "uart_tx.h"
#include "foc.h"

#include <string.h>

#define VOFA_TX_RING_SIZE       2048U
#define VOFA_FRAME_LEN          (VOFA_CHANNEL_COUNT * 4U + 4U)

static uint8_t s_tx_ring[VOFA_TX_RING_SIZE];
static UartTxChannel s_tx;
static UART_HandleTypeDef *s_huart = NULL;
static uint16_t s_rate_hz = 0U;
static uint32_t s_last_tick = 0U;
static uint32_t s_phase = 0U;

static void put_f32_le(uint8_t *p, float value)
{
  memcpy(p, &value, sizeof(value));
}

void VOFA_Init(UART_HandleTypeDef *huart)
{
  s_huart = huart;
  UART_TX_Init(&s_tx, huart, s_tx_ring, (uint16_t)sizeof(s_tx_ring));
  s_rate_hz = 1000U;
  s_phase = 0U;
  s_last_tick = HAL_GetTick();
}

void VOFA_SetRate(uint16_t hz)
{
  if (hz > VOFA_MAX_HZ)
  {
    hz = VOFA_MAX_HZ;
  }
  s_rate_hz = hz;
  s_phase = 0U;
  s_last_tick = HAL_GetTick();
}

uint16_t VOFA_GetRate(void)
{
  return s_rate_hz;
}

void VOFA_Task(void)
{
  uint8_t frame[VOFA_FRAME_LEN];
  uint32_t now;
  uint32_t elapsed;
  float channels[VOFA_CHANNEL_COUNT];

  if ((s_huart == NULL) || (s_rate_hz == 0U))
  {
    return;
  }

  now = HAL_GetTick();
  elapsed = (uint32_t)(now - s_last_tick);
  s_last_tick = now;
  if (elapsed > 50U)
  {
    elapsed = 50U;
  }
  s_phase += elapsed * (uint32_t)s_rate_hz;
  if (s_phase < 1000U)
  {
    return;
  }
  s_phase %= 1000U;

  channels[0] = FOC_GetCurrent(0U);
  channels[1] = FOC_GetCurrent(1U);
  channels[2] = FOC_GetCurrent(2U);
  channels[3] = FOC_GetId();
  channels[4] = FOC_GetIq();
  channels[5] = FOC_GetIqRef();
  channels[6] = FOC_GetVd();
  channels[7] = FOC_GetVq();
  channels[8] = FOC_GetSpeedRpm();
  channels[9] = FOC_GetPositionDeg();
  channels[10] = FOC_GetElectricalAngleDeg();
  channels[11] = FOC_GetDuty(0U);
  channels[12] = FOC_GetDuty(1U);
  channels[13] = FOC_GetDuty(2U);
  channels[14] = FOC_GetVbus();
  channels[15] = FOC_GetTarget();

  for (uint8_t i = 0U; i < VOFA_CHANNEL_COUNT; i++)
  {
    put_f32_le(&frame[i * 4U], channels[i]);
  }
  frame[64] = 0x00U;
  frame[65] = 0x00U;
  frame[66] = 0x80U;
  frame[67] = 0x7FU;

  (void)UART_TX_TrySend(&s_tx, frame, (uint16_t)sizeof(frame));
}
