/**
  ******************************************************************************
  * @file    mt6701.c
  * @brief   MT6701CT SSI angle sensor driver (bit-banged, CRC checked).
  *
  * SSI timing used here:
  *   - TCLK minimum is 64 ns.  This driver uses 12 CPU cycles high and
  *     12 CPU cycles low (about 143 ns at 168 MHz, 7 MHz clock).
  *   - Data is launched on the CLK rising edge and sampled after the falling
  *     edge, as recommended by the MT6701 datasheet.
  *   - CSN low setup and CSN high recovery are 20 CPU cycles each.
  ******************************************************************************
  */
#include "mt6701.h"
#include "main.h"

#include <math.h>

#define MT6701_CPU_HZ              168000000UL
/* 12 cycles at 168 MHz gives a ~71 ns half period and ~143 ns TCLK. */
#define MT6701_HALF_PERIOD_CYCLES  (MT6701_CPU_HZ / 14000000UL)
#define MT6701_SETUP_CYCLES        (MT6701_CPU_HZ / 8400000UL)

#define ENC_CSN_LOW()   (ENC_CSN_GPIO_Port->BSRR = ((uint32_t)ENC_CSN_Pin << 16U))
#define ENC_CSN_HIGH()  (ENC_CSN_GPIO_Port->BSRR = (uint32_t)ENC_CSN_Pin)
#define ENC_CLK_LOW()   (ENC_CLK_GPIO_Port->BSRR = ((uint32_t)ENC_CLK_Pin << 16U))
#define ENC_CLK_HIGH()  (ENC_CLK_GPIO_Port->BSRR = (uint32_t)ENC_CLK_Pin)
#define ENC_DO_READ()   (((ENC_DO_GPIO_Port->IDR & ENC_DO_Pin) != 0U) ? 1U : 0U)

static uint8_t s_dwt_ready = 0U;

static void mt6701_delay_cycles(uint32_t cycles)
{
  uint32_t start = DWT->CYCCNT;

  while ((uint32_t)(DWT->CYCCNT - start) < cycles)
  {
    __NOP();
  }
}

uint8_t MT6701_CRC6(uint32_t data18)
{
  uint8_t crc = 0U;
  int8_t bit;

  /* XOR-MSBB implementation of X^6 + X + 1, data MSB first. */
  for (bit = 17; bit >= 0; bit--)
  {
    crc ^= (uint8_t)(((data18 >> (uint32_t)bit) & 1U) << 5);
    if ((crc & 0x20U) != 0U)
    {
      crc = (uint8_t)(((crc << 1) & 0x3FU) ^ 0x03U);
    }
    else
    {
      crc = (uint8_t)((crc << 1) & 0x3FU);
    }
  }
  return crc;
}

void MT6701_Init(void)
{
  /* The DWT cycle counter is independently enabled per core. */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  s_dwt_ready = 1U;

  ENC_CSN_HIGH();
  ENC_CLK_LOW();
  mt6701_delay_cycles(MT6701_SETUP_CYCLES);
}

uint8_t MT6701_Read(MT6701_Sample *sample)
{
  uint32_t raw = 0U;
  uint8_t i;

  if (sample == NULL)
  {
    return 0U;
  }

  if (s_dwt_ready == 0U)
  {
    MT6701_Init();
  }

  ENC_CLK_LOW();
  ENC_CSN_LOW();
  mt6701_delay_cycles(MT6701_SETUP_CYCLES);

  /* 24 clock pulses, MSB first. */
  for (i = 0U; i < 24U; i++)
  {
    ENC_CLK_HIGH();
    mt6701_delay_cycles(MT6701_HALF_PERIOD_CYCLES);

    /* Falling edge: the sensor holds the bit, sample here. */
    ENC_CLK_LOW();
    if (ENC_DO_READ() != 0U)
    {
      raw |= (uint32_t)(1UL << (23U - i));
    }
    mt6701_delay_cycles(MT6701_HALF_PERIOD_CYCLES);
  }

  /* T_L: leave CSN high for at least half a clock period. */
  mt6701_delay_cycles(MT6701_SETUP_CYCLES);
  ENC_CSN_HIGH();
  mt6701_delay_cycles(MT6701_SETUP_CYCLES);

  sample->raw = raw;
  sample->angle = (uint16_t)((raw >> 10) & 0x3FFFU);
  sample->status = (uint8_t)((raw >> 6) & 0x0FU);
  sample->crc_ok = (uint8_t)((MT6701_CRC6(raw >> 6) == (raw & 0x3FU)) ? 1U : 0U);
  return sample->crc_ok;
}

float MT6701_CountsToRadians(uint16_t counts)
{
  return ((float)counts * 6.28318530718f) / 16384.0f;
}
