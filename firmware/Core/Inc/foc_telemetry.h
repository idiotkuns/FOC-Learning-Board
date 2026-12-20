/**
  ******************************************************************************
  * @file    foc_telemetry.h
  * @brief   Compact binary telemetry stream for the FOC phone host (USART2).
  *
  * Frame layout (little-endian):
  *   AA 55 82 29 | 41-byte payload | CRC16 low | CRC16 high
  *   payload:
  *     u16 seq, u8 mode, u8 flags, u8 enc_status, u8 pp, i8 dir, u8 reserved
  *     i16 ia, ib, ic, id, iq, iref, vd, vq          (mA)
  *     i16 speed_rpm                                (0.1 rpm)
  *     i32 mechanical_deg                           (0.01 deg)
  *     u16 electrical_deg                           (0.01 deg)
  *     i32 target                                   (0.001 unit, mode-dependent)
  *     u8 duty_a, duty_b, duty_c                    (0..255 = 0..100 %)
  *     u8 vbus                                      (0.2 V)
  *     u8 current_limit                             (0.05 A)
  *
  * CRC16 is CCITT-FALSE (poly 0x1021, init 0xFFFF) over TYPE, LEN, payload
  * (43 bytes, starting at frame byte 2).  Maximum rate is 200 Hz.
  ******************************************************************************
  */
#ifndef __FOC_TELEMETRY_H
#define __FOC_TELEMETRY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define FOC_TELEMETRY_TYPE          0x82U
#define FOC_TELEMETRY_PAYLOAD_LEN   41U
#define FOC_TELEMETRY_FRAME_LEN     (4U + FOC_TELEMETRY_PAYLOAD_LEN + 2U)
#define FOC_TELEMETRY_MAX_HZ        200U

/** @brief Reset the stream to stopped. */
void FOC_Telemetry_Init(void);

/**
  * @brief Set the telemetry rate; 0 stops the stream.
  * @param hz 0..FOC_TELEMETRY_MAX_HZ, values above the maximum are clamped.
  */
void FOC_Telemetry_SetRate(uint16_t hz);

/** @brief Current stream rate in Hz (0 = off). */
uint16_t FOC_Telemetry_GetRate(void);

/**
  * @brief Send one frame when the configured interval has elapsed.
  *        Frames are dropped rather than waiting when the TX ring is full.
  *        Call from the main loop, never from an ISR.
  */
void FOC_Telemetry_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* __FOC_TELEMETRY_H */
