/**
  ******************************************************************************
  * @file    mt6701.h
  * @brief   MT6701CT 14-bit magnetic angle sensor, SSI mode.
  *
  * Wiring (from the board schematic):
  *   PB6  <- MT6701 DO   (A/SDA/DO)
  *   PB7  -> MT6701 CLK  (B/SCL/CLK)
  *   PB9  -> MT6701 CSN  (Z/SSI_CSN)
  *   R15 is not fitted, so the sensor is in SSI mode.
  *
  * SSI frame (24 bits, MSB first):
  *   [23:10] D[13:0]  angle, 0 .. 16383
  *   [9:6]   Mg[3:0]  field / push / speed status
  *   [5:0]   CRC[5:0] CRC-6, polynomial X^6 + X + 1
  *
  * The bit-bang timing uses the Cortex-M4 DWT cycle counter and must run at
  * 168 MHz unless MT6701_CPU_HZ is changed in mt6701.c.
  ******************************************************************************
  */
#ifndef __MT6701_H
#define __MT6701_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint32_t raw;       /**< Complete 24-bit SSI word. */
  uint16_t angle;     /**< 14-bit angle, 0 .. 16383. */
  uint8_t  status;    /**< Mg[3:0] field, push and overspeed status. */
  uint8_t  crc_ok;    /**< 1 when the received CRC matches the frame. */
} MT6701_Sample;

/**
  * @brief Enable the DWT cycle counter and park the SSI bus idle.
  */
void MT6701_Init(void);

/**
  * @brief Read one 24-bit SSI frame.
  * @param sample Destination for the decoded frame.
  * @return 1 when the CRC is valid, 0 when it is not or sample is NULL.
  *
  * This function busy-waits for the SSI clock and is intended to be called
  * from the 20 kHz FOC interrupt, not from several contexts at once.
  */
uint8_t MT6701_Read(MT6701_Sample *sample);

/**
  * @brief Compute the MT6701 CRC-6 over an 18-bit data word.
  * @param data18 D[13:0] in bits 17:4 and Mg[3:0] in bits 3:0.
  */
uint8_t MT6701_CRC6(uint32_t data18);

/**
  * @brief Convert a 14-bit angle to electrical/mechanical radians.
  */
float MT6701_CountsToRadians(uint16_t counts);

#ifdef __cplusplus
}
#endif

#endif /* __MT6701_H */
