/**
  ******************************************************************************
  * @file    foc_telemetry.c
  * @brief   Compact binary telemetry sender for the FOC phone host.
  ******************************************************************************
  */
#include "foc_telemetry.h"
#include "foc.h"
#include "jdy31_led.h"

#include <string.h>

static uint16_t s_rate_hz = 0U;
static uint16_t s_seq = 0U;
static uint32_t s_last_tick = 0U;
static uint32_t s_phase = 0U;

static void put_u16_le(uint8_t *p, uint16_t value)
{
  p[0] = (uint8_t)(value & 0xFFU);
  p[1] = (uint8_t)((value >> 8) & 0xFFU);
}

static void put_i16_le(uint8_t *p, int16_t value)
{
  put_u16_le(p, (uint16_t)value);
}

static void put_i32_le(uint8_t *p, int32_t value)
{
  uint32_t v = (uint32_t)value;

  p[0] = (uint8_t)(v & 0xFFU);
  p[1] = (uint8_t)((v >> 8) & 0xFFU);
  p[2] = (uint8_t)((v >> 16) & 0xFFU);
  p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static int16_t amps_to_i16(float amps)
{
  float scaled = amps * 1000.0f;

  if (scaled > 32767.0f)
  {
    scaled = 32767.0f;
  }
  else if (scaled < -32768.0f)
  {
    scaled = -32768.0f;
  }
  if (scaled >= 0.0f)
  {
    return (int16_t)(scaled + 0.5f);
  }
  return (int16_t)(scaled - 0.5f);
}

static int16_t speed_to_i16(float rpm)
{
  float scaled = rpm * 10.0f;

  if (scaled > 32767.0f)
  {
    scaled = 32767.0f;
  }
  else if (scaled < -32768.0f)
  {
    scaled = -32768.0f;
  }
  if (scaled >= 0.0f)
  {
    return (int16_t)(scaled + 0.5f);
  }
  return (int16_t)(scaled - 0.5f);
}

static int32_t degrees_to_i32_001(float degrees)
{
  float scaled = degrees * 100.0f;

  if (scaled > 2147483000.0f)
  {
    scaled = 2147483000.0f;
  }
  else if (scaled < -2147483000.0f)
  {
    scaled = -2147483000.0f;
  }
  if (scaled >= 0.0f)
  {
    return (int32_t)(scaled + 0.5f);
  }
  return (int32_t)(scaled - 0.5f);
}

static int32_t target_to_i32(float target)
{
  float scaled = target * 1000.0f;

  if (scaled > 2147483000.0f)
  {
    scaled = 2147483000.0f;
  }
  else if (scaled < -2147483000.0f)
  {
    scaled = -2147483000.0f;
  }
  if (scaled >= 0.0f)
  {
    return (int32_t)(scaled + 0.5f);
  }
  return (int32_t)(scaled - 0.5f);
}

static uint16_t elec_to_u16(float degrees)
{
  uint32_t scaled;

  while (degrees < 0.0f)
  {
    degrees += 360.0f;
  }
  while (degrees >= 360.0f)
  {
    degrees -= 360.0f;
  }
  scaled = (uint32_t)(degrees * 100.0f + 0.5f);
  if (scaled > 35999U)
  {
    scaled = 35999U;
  }
  return (uint16_t)scaled;
}

static uint8_t duty_to_u8(float duty)
{
  if (duty < 0.0f)
  {
    duty = 0.0f;
  }
  else if (duty > 1.0f)
  {
    duty = 1.0f;
  }
  return (uint8_t)(duty * 255.0f + 0.5f);
}

static uint8_t volts_to_u8(float volts)
{
  float scaled = volts / 0.2f;

  if (scaled < 0.0f)
  {
    scaled = 0.0f;
  }
  else if (scaled > 255.0f)
  {
    scaled = 255.0f;
  }
  return (uint8_t)(scaled + 0.5f);
}

static uint8_t amps_to_u8(float amps)
{
  float scaled = amps / 0.05f;

  if (scaled < 0.0f)
  {
    scaled = 0.0f;
  }
  else if (scaled > 255.0f)
  {
    scaled = 255.0f;
  }
  return (uint8_t)(scaled + 0.5f);
}

static uint16_t crc16_ccitt(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xFFFFU;

  while (length-- > 0U)
  {
    crc ^= (uint16_t)((uint16_t)(*data++) << 8);
    for (uint8_t i = 0U; i < 8U; i++)
    {
      if ((crc & 0x8000U) != 0U)
      {
        crc = (uint16_t)((crc << 1) ^ 0x1021U);
      }
      else
      {
        crc = (uint16_t)(crc << 1);
      }
    }
  }
  return crc;
}

void FOC_Telemetry_Init(void)
{
  s_rate_hz = 0U;
  s_seq = 0U;
  s_last_tick = HAL_GetTick();
  s_phase = 0U;
}

void FOC_Telemetry_SetRate(uint16_t hz)
{
  if (hz > FOC_TELEMETRY_MAX_HZ)
  {
    hz = FOC_TELEMETRY_MAX_HZ;
  }

  s_rate_hz = hz;
  s_last_tick = HAL_GetTick();
  s_phase = 0U;
}

uint16_t FOC_Telemetry_GetRate(void)
{
  return s_rate_hz;
}

void FOC_Telemetry_Task(void)
{
  uint8_t frame[FOC_TELEMETRY_FRAME_LEN];
  uint8_t *p;
  uint8_t flags = 0U;
  uint32_t now;
  uint32_t elapsed;
  uint16_t crc;

  if (s_rate_hz == 0U)
  {
    return;
  }

  now = HAL_GetTick();
  elapsed = (uint32_t)(now - s_last_tick);
  s_last_tick = now;
  if (elapsed > 100U)
  {
    elapsed = 100U;
  }
  s_phase += elapsed * (uint32_t)s_rate_hz;
  if (s_phase < 1000U)
  {
    return;
  }
  s_phase %= 1000U;

  frame[0] = 0xAAU;
  frame[1] = 0x55U;
  frame[2] = FOC_TELEMETRY_TYPE;
  frame[3] = FOC_TELEMETRY_PAYLOAD_LEN;

  p = &frame[4];
  put_u16_le(&p[0], s_seq);
  p[2] = (uint8_t)FOC_GetMode();

  if (FOC_IsCalibrated() != 0U)
  {
    flags |= 0x01U;
  }
  if (FOC_IsAligned() != 0U)
  {
    flags |= 0x02U;
  }
  if (FOC_IsEncoderValid() != 0U)
  {
    flags |= 0x04U;
  }
  p[3] = flags;
  p[4] = FOC_GetEncoderStatus();
  p[5] = FOC_GetPolePairs();
  p[6] = (uint8_t)FOC_GetDirection();
  p[7] = 0U;

  put_i16_le(&p[8], amps_to_i16(FOC_GetCurrent(0U)));
  put_i16_le(&p[10], amps_to_i16(FOC_GetCurrent(1U)));
  put_i16_le(&p[12], amps_to_i16(FOC_GetCurrent(2U)));
  put_i16_le(&p[14], amps_to_i16(FOC_GetId()));
  put_i16_le(&p[16], amps_to_i16(FOC_GetIq()));
  put_i16_le(&p[18], amps_to_i16(FOC_GetIqRef()));
  put_i16_le(&p[20], amps_to_i16(FOC_GetVd()));
  put_i16_le(&p[22], amps_to_i16(FOC_GetVq()));
  put_i16_le(&p[24], speed_to_i16(FOC_GetSpeedRpm()));
  put_i32_le(&p[26], degrees_to_i32_001(FOC_GetPositionDeg()));
  put_u16_le(&p[30], elec_to_u16(FOC_GetElectricalAngleDeg()));
  put_i32_le(&p[32], target_to_i32(FOC_GetTarget()));
  p[36] = duty_to_u8(FOC_GetDuty(0U));
  p[37] = duty_to_u8(FOC_GetDuty(1U));
  p[38] = duty_to_u8(FOC_GetDuty(2U));
  p[39] = volts_to_u8(FOC_GetVbus());
  p[40] = amps_to_u8(FOC_GetCurrentLimit());

  crc = crc16_ccitt(&frame[2], (uint16_t)(2U + FOC_TELEMETRY_PAYLOAD_LEN));
  frame[45] = (uint8_t)(crc & 0xFFU);
  frame[46] = (uint8_t)((crc >> 8) & 0xFFU);

  if (JDY31_TrySendBytes(frame, (uint16_t)sizeof(frame)) != 0U)
  {
    s_seq++;
  }
}
