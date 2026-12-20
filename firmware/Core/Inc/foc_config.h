/**
  ******************************************************************************
  * @file    foc_config.h
  * @brief   Board and control-loop constants for the STM32F407 FOC board.
  *
  * Hardware (from SCH_Schematic1_2026-12-12.pdf):
  *   TIM1 CH1/1N : PE9 / PE8  -> DRV8300D INHA / INLA (phase A)
  *   TIM1 CH2/2N : PE11 / PE10 -> DRV8300D INHB / INLB (phase B)
  *   TIM1 CH3/3N : PE13 / PE12 -> DRV8300D INHC / INLC (phase C)
  *   ADC1 IN10/11/12 : PC0 / PC1 / PC2 (INA4181A2 outputs A/B/C)
  *   Shunts: 10 mOhm, amplifier gain: 50 V/V, reference: 1.65 V
  *   MT6701: PB6 DO, PB7 CLK, PB9 CSN
  *
  * TIM1: 168 MHz, center-aligned, ARR = 4199, 20 kHz.
  * ADC:  PCLK2/4 = 21 MHz, injected group triggered by TIM1 TRGO.
  *
  * If the motor direction is opposite to the sensor, use FOC DIR -1.
  * If the current reading has the wrong sign, change FOC_CURRENT_SIGN.
  ******************************************************************************
  */
#ifndef __FOC_CONFIG_H
#define __FOC_CONFIG_H

/* Electrical and timing constants. */
#define FOC_PWM_FREQ_HZ            20000.0f
#define FOC_CONTROL_DT_S           (1.0f / FOC_PWM_FREQ_HZ)
#define FOC_OUTER_DIVIDER          20U       /* 20 kHz / 20 = 1 kHz outer loops */
#define FOC_OUTER_DT_S             (FOC_CONTROL_DT_S * (float)FOC_OUTER_DIVIDER)

/* TIM1 compare value for the ADC trigger.  With ARR=4199, 3840 is 360 timer
 * ticks, about 2.14 us, before the center-aligned peak.  This gives the three
 * injected ADC conversions time to finish while all low-side switches are on.
 */
#define FOC_ADC_TRIGGER_CCR        3840U
#define FOC_TIM_ARR                4199U

/* Current-sense chain. */
#define FOC_ADC_VREF               3.3f
#define FOC_ADC_FULL_SCALE         4095.0f
#define FOC_SHUNT_OHM              0.010f
#define FOC_OPAMP_GAIN             50.0f
/* Positive ADC value means current flows from the phase node to GND, so the
 * phase current into the motor is negative. */
#define FOC_CURRENT_SIGN           (-1.0f)
#define FOC_CURRENT_SCALE          (FOC_ADC_VREF / \
                                    (FOC_ADC_FULL_SCALE * FOC_OPAMP_GAIN * FOC_SHUNT_OHM))

/* Current-offset calibration. */
#define FOC_CAL_SAMPLES            1024U
#define FOC_ADC_OFFSET_MIN         1000U
#define FOC_ADC_OFFSET_MAX         3000U

/* Defaults; all can be changed through the FOC console. */
#define FOC_VBUS_DEFAULT_V         12.0f
#define FOC_VBUS_MIN_V             6.0f
#define FOC_VBUS_MAX_V             30.0f
#define FOC_CURRENT_LIMIT_DEFAULT_A 2.0f
#define FOC_CURRENT_LIMIT_MAX_A    3.0f
#define FOC_POLE_PAIRS_DEFAULT     7U
#define FOC_POLE_PAIRS_MAX         32U

/* Duty-cycle limits.  The upper limit must leave enough low-side on-time for
 * the three injected ADC conversions at the current-sense shunts. */
#define FOC_DUTY_MIN               0.02f
#define FOC_DUTY_MAX               0.85f

/* Current loop, voltage mode.  The bus voltage is applied as a voltage vector
 * after inverse Park and SVPWM min/max zero-sequence injection. */
#define FOC_CURRENT_KP             0.5f     /* V / A */
#define FOC_CURRENT_KI             100.0f   /* V / (A*s) */
#define FOC_VOLTAGE_LIMIT_RATIO    0.40f

/* Outer loops. */
#define FOC_SPEED_KP               0.002f   /* A / rpm */
#define FOC_SPEED_KI               0.02f    /* A / (rpm*s) */
#define FOC_SPEED_REF_MAX_RPM      3000.0f
#define FOC_SPEED_FILTER           0.10f    /* 1 kHz speed low-pass coefficient */
#define FOC_POS_KP                 2.0f     /* rpm / degree */
#define FOC_POS_SPEED_LIMIT_RPM    300.0f

/* Open-loop and alignment. */
#define FOC_OPEN_MAX_HZ            500.0f
#define FOC_OPEN_CURRENT_MIN_A     0.05f
#define FOC_ALIGN_CURRENT_A        0.8f
#define FOC_ALIGN_TIME_S           1.0f

/* Encoder supervision. */
#define FOC_ENC_ERROR_LIMIT        100U     /* 5 ms of consecutive CRC errors */

#endif /* __FOC_CONFIG_H */
