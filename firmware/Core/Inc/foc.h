/**
  ******************************************************************************
  * @file    foc.h
  * @brief   Field-oriented control for the STM32F407 three-phase board.
  *
  * Supported modes:
  *   STOP    - power stage disabled, telemetry still active
  *   CAL     - measure ADC zero-current offsets with the power stage disabled
  *   ALIGN   - inject a fixed d-axis current to find the encoder offset
  *   OPEN    - forced-angle open-loop current control (frequency + current)
  *   TORQUE  - encoder-based d/q current loop (Iq command)
  *   SPEED   - outer speed PI -> Iq -> current loop
  *   POS     - outer position P -> speed PI -> Iq -> current loop
  *
  * The current loop runs in the ADC injected-conversion callback at 20 kHz.
  * The 1 kHz speed/position loops are also executed from that callback.
  ******************************************************************************
  */
#ifndef __FOC_H
#define __FOC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "main.h"

typedef enum
{
  FOC_MODE_STOP = 0,
  FOC_MODE_CAL,
  FOC_MODE_ALIGN,
  FOC_MODE_OPEN,
  FOC_MODE_TORQUE,
  FOC_MODE_SPEED,
  FOC_MODE_POS
} FocMode;

/**
  * @brief Initialise TIM1/ADC/encoder, start the 20 kHz loop and auto-calibrate
  *        the current-sense offsets.  Call once after MX_*_Init().
  */
void FOC_Init(void);

/**
  * @brief Stop the power stage immediately and clear all loop states.
  * @note Safe to call from the main loop.  The 20 kHz ADC ISR keeps running
  *       so telemetry remains valid.
  */
void FOC_Stop(void);

/** @brief Start current-offset calibration (requires STOP mode). */
uint8_t FOC_StartCalibration(void);

/** @brief Start rotor alignment (requires calibration and STOP mode). */
uint8_t FOC_StartAlign(void);

/**
  * @brief Start open-loop forced-angle operation, or update its target while
  *        already in OPEN mode.
  * @param electrical_hz Electrical frequency, 0.1 .. FOC_OPEN_MAX_HZ.
  * @param current_a RMS/amplitude command, positive, within the current limit.
  */
uint8_t FOC_StartOpen(float electrical_hz, float current_a);

/**
  * @brief Start closed-loop torque/current mode, or update Iq while already
  *        in TORQUE mode (requires alignment).
  */
uint8_t FOC_StartTorque(float current_a);

/**
  * @brief Start closed-loop speed mode, or update the speed target while
  *        already in SPEED mode (requires alignment).
  */
uint8_t FOC_StartSpeed(float rpm);

/**
  * @brief Start closed-loop position mode, or update the position target while
  *        already in POS mode (requires alignment).
  */
uint8_t FOC_StartPosition(float degrees);

/** @brief Change sensor direction (+1 or -1); stops and invalidates alignment. */
uint8_t FOC_SetDirection(int8_t direction);

/** @brief Change motor pole pairs; stops and invalidates alignment. */
uint8_t FOC_SetPolePairs(uint8_t pole_pairs);

/** @brief Change current limit in amperes (allowed while running). */
uint8_t FOC_SetCurrentLimit(float current_a);

/** @brief Change assumed DC bus voltage in volts (requires STOP mode). */
uint8_t FOC_SetVbus(float volts);

/** @brief Set a manual electrical angle offset in degrees (advanced). */
uint8_t FOC_SetElectricalOffset(float degrees);

/** @brief Read-only telemetry and state accessors. */
FocMode FOC_GetMode(void);
const char *FOC_ModeName(FocMode mode);
uint8_t FOC_IsCalibrated(void);
uint8_t FOC_IsAligned(void);
uint8_t FOC_IsEncoderValid(void);
uint8_t FOC_GetEncoderStatus(void);
uint32_t FOC_GetIsrCount(void);
float FOC_GetCurrent(uint8_t phase);
float FOC_GetId(void);
float FOC_GetIq(void);
float FOC_GetIqRef(void);
float FOC_GetVd(void);
float FOC_GetVq(void);
float FOC_GetSpeedRpm(void);
float FOC_GetPositionDeg(void);
float FOC_GetElectricalAngleDeg(void);
/** @brief Target in the current mode: OPEN Hz, TORQUE A, SPEED rpm, POS deg. */
float FOC_GetTarget(void);
float FOC_GetTargetCurrent(void);
float FOC_GetTargetSpeedRpm(void);
float FOC_GetTargetPositionDeg(void);
float FOC_GetVbus(void);
float FOC_GetCurrentLimit(void);
float FOC_GetElectricalOffsetDeg(void);
float FOC_GetDuty(uint8_t phase);
uint8_t FOC_GetPolePairs(void);
int8_t FOC_GetDirection(void);

/**
  * @brief Strong override of the HAL ADC injected-conversion callback.
  *        It performs the 20 kHz current loop.  Do not call from main context.
  */
void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *hadc);

#ifdef __cplusplus
}
#endif

#endif /* __FOC_H */
