/**
  ******************************************************************************
  * @file    foc.c
  * @brief   Sensor-based FOC with open-loop, torque, speed and position modes.
  *
  * Control structure
  * -----------------
  *   ADC injected conversion complete (20 kHz, TIM1 CH4 trigger)
  *     -> read phase currents from INA4181 + 10 mOhm shunts
  *     -> read MT6701 SSI angle, unwrap position, compute electrical angle
  *     -> every 20 interrupts (1 kHz): speed filter, speed PI / position P
  *     -> current PI in d/q frame (20 kHz)
  *     -> inverse Park + SVPWM -> TIM1 CCR1..3
  *
  * Safety
  * ------
  *   - The timer/CH4 and ADC trigger keep running with MOE disabled, so STOP
  *     mode still measures currents and the encoder.
  *   - Closed-loop modes require a completed current-offset calibration and
  *     a completed rotor alignment (FOC ALIGN).
  *   - Encoder CRC errors stop closed-loop modes after 5 ms.
  ******************************************************************************
  */
#include "foc.h"
#include "foc_config.h"
#include "mt6701.h"
#include "adc.h"
#include "tim.h"

#include <math.h>
#include <stddef.h>

/* ------------------------------------------------------------------------- */
/* Constants                                                                 */
/* ------------------------------------------------------------------------- */

#define FOC_TWO_PI                 6.28318530718f
#define FOC_INV_SQRT3              0.57735026919f
#define FOC_SQRT3_OVER_2           0.86602540378f
#define FOC_RAD_TO_DEG             57.2957795131f
#define FOC_DEG_TO_RAD             0.01745329252f
#define FOC_RAD_S_TO_RPM           9.54929658551f

/* ------------------------------------------------------------------------- */
/* Shared state                                                              */
/* ------------------------------------------------------------------------- */

static volatile FocMode s_mode = FOC_MODE_STOP;

static volatile uint8_t s_calibrated = 0U;
static volatile uint8_t s_aligned = 0U;

static volatile uint8_t  s_enc_valid = 0U;
static volatile uint8_t  s_enc_status = 0U;
static volatile uint32_t s_enc_error_count = 0U;
static uint16_t          s_last_raw = 0U;
static uint8_t           s_have_last_raw = 0U;

static volatile uint32_t s_isr_count = 0U;
static volatile uint32_t s_outer_count = 0U;

/* Electrical angles are maintained in the sensor direction.  After ALIGN
 * both mechanical and electrical angles are reset to zero at the aligned
 * rotor position, so no separate offset is needed for the aligned state. */
static volatile float s_mech_angle_rad = 0.0f;
static volatile float s_elec_angle_rad = 0.0f;
static volatile float s_elec_offset_rad = 0.0f;
static volatile float s_position_deg = 0.0f;
static volatile float s_speed_rpm = 0.0f;
static volatile float s_speed_last_angle = 0.0f;

static volatile float s_ia = 0.0f;
static volatile float s_ib = 0.0f;
static volatile float s_ic = 0.0f;
static volatile float s_id = 0.0f;
static volatile float s_iq = 0.0f;
static volatile float s_iq_ref = 0.0f;
static volatile float s_vd = 0.0f;
static volatile float s_vq = 0.0f;
static volatile float s_theta_used = 0.0f;
static volatile float s_duty[3] = {0.0f, 0.0f, 0.0f};

static volatile float s_offset_a = 2048.0f;
static volatile float s_offset_b = 2048.0f;
static volatile float s_offset_c = 2048.0f;
static volatile uint32_t s_cal_count = 0U;
static volatile uint32_t s_cal_sum_a = 0U;
static volatile uint32_t s_cal_sum_b = 0U;
static volatile uint32_t s_cal_sum_c = 0U;

static volatile float s_vbus = FOC_VBUS_DEFAULT_V;
static volatile float s_current_limit = FOC_CURRENT_LIMIT_DEFAULT_A;
static volatile uint8_t s_pole_pairs = FOC_POLE_PAIRS_DEFAULT;
static volatile int8_t s_direction = 1;

static volatile float s_target_speed_rpm = 0.0f;
static volatile float s_target_pos_deg = 0.0f;
static volatile float s_open_hz = 0.0f;
static volatile float s_open_angle_rad = 0.0f;
static volatile uint32_t s_align_ticks = 0U;

/* PI integrators. */
static volatile float s_current_int_d = 0.0f;
static volatile float s_current_int_q = 0.0f;
static volatile float s_speed_int = 0.0f;

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static uint32_t foc_enter_critical(void)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  return primask;
}

static void foc_exit_critical(uint32_t primask)
{
  __set_PRIMASK(primask);
}

static float foc_clamp(float value, float minimum, float maximum)
{
  if (value < minimum)
  {
    return minimum;
  }
  if (value > maximum)
  {
    return maximum;
  }
  return value;
}

static void foc_reset_pi(void)
{
  s_current_int_d = 0.0f;
  s_current_int_q = 0.0f;
  s_speed_int = 0.0f;
}

static void foc_force_moe_off(void)
{
  __HAL_TIM_MOE_DISABLE(&htim1);
  htim1.Instance->CCR1 = 0U;
  htim1.Instance->CCR2 = 0U;
  htim1.Instance->CCR3 = 0U;
  s_duty[0] = 0.0f;
  s_duty[1] = 0.0f;
  s_duty[2] = 0.0f;
}

static void foc_stop_from_isr(void)
{
  __HAL_TIM_MOE_DISABLE(&htim1);
  htim1.Instance->CCR1 = 0U;
  htim1.Instance->CCR2 = 0U;
  htim1.Instance->CCR3 = 0U;
  s_duty[0] = 0.0f;
  s_duty[1] = 0.0f;
  s_duty[2] = 0.0f;
  s_mode = FOC_MODE_STOP;
  s_iq_ref = 0.0f;
  s_target_speed_rpm = 0.0f;
  s_target_pos_deg = 0.0f;
  s_current_int_d = 0.0f;
  s_current_int_q = 0.0f;
  s_speed_int = 0.0f;
}

/* ------------------------------------------------------------------------- */
/* Encoder and current measurement                                           */
/* ------------------------------------------------------------------------- */

static void foc_update_encoder(void)
{
  MT6701_Sample sample;

  if (MT6701_Read(&sample) != 0U)
  {
    if (s_have_last_raw != 0U)
    {
      int16_t diff = (int16_t)((int16_t)sample.angle - (int16_t)s_last_raw);
      float delta_rad;

      if (diff > 8192)
      {
        diff = (int16_t)(diff - 16384);
      }
      else if (diff < -8192)
      {
        diff = (int16_t)(diff + 16384);
      }

      delta_rad = ((float)diff * FOC_TWO_PI / 16384.0f) *
                  (float)s_direction;

      s_mech_angle_rad += delta_rad;
      s_elec_angle_rad += delta_rad * (float)s_pole_pairs;

      while (s_elec_angle_rad >= FOC_TWO_PI)
      {
        s_elec_angle_rad -= FOC_TWO_PI;
      }
      while (s_elec_angle_rad < 0.0f)
      {
        s_elec_angle_rad += FOC_TWO_PI;
      }

      s_position_deg = s_mech_angle_rad * FOC_RAD_TO_DEG;
    }

    s_last_raw = sample.angle;
    s_have_last_raw = 1U;
    s_enc_status = sample.status;
    s_enc_error_count = 0U;
    s_enc_valid = 1U;
  }
  else
  {
    s_enc_status = sample.status;
    s_enc_valid = 0U;
    if (s_enc_error_count != 0xFFFFFFFFUL)
    {
      s_enc_error_count++;
    }
  }
}

static void foc_update_currents(uint16_t raw_a, uint16_t raw_b, uint16_t raw_c)
{
  s_ia = ((float)raw_a - s_offset_a) * FOC_CURRENT_SCALE * FOC_CURRENT_SIGN;
  s_ib = ((float)raw_b - s_offset_b) * FOC_CURRENT_SCALE * FOC_CURRENT_SIGN;
  s_ic = ((float)raw_c - s_offset_c) * FOC_CURRENT_SCALE * FOC_CURRENT_SIGN;
}

static void foc_calibration_step(uint16_t raw_a, uint16_t raw_b, uint16_t raw_c)
{
  s_cal_sum_a += (uint32_t)raw_a;
  s_cal_sum_b += (uint32_t)raw_b;
  s_cal_sum_c += (uint32_t)raw_c;
  s_cal_count++;

  if (s_cal_count >= FOC_CAL_SAMPLES)
  {
    float offset_a = (float)s_cal_sum_a / (float)s_cal_count;
    float offset_b = (float)s_cal_sum_b / (float)s_cal_count;
    float offset_c = (float)s_cal_sum_c / (float)s_cal_count;

    if ((offset_a >= (float)FOC_ADC_OFFSET_MIN) &&
        (offset_a <= (float)FOC_ADC_OFFSET_MAX) &&
        (offset_b >= (float)FOC_ADC_OFFSET_MIN) &&
        (offset_b <= (float)FOC_ADC_OFFSET_MAX) &&
        (offset_c >= (float)FOC_ADC_OFFSET_MIN) &&
        (offset_c <= (float)FOC_ADC_OFFSET_MAX))
    {
      s_offset_a = offset_a;
      s_offset_b = offset_b;
      s_offset_c = offset_c;
      s_calibrated = 1U;
    }
    else
    {
      s_calibrated = 0U;
    }

    s_mode = FOC_MODE_STOP;
    s_iq_ref = 0.0f;
  }
}

/* ------------------------------------------------------------------------- */
/* Outer loops (1 kHz)                                                       */
/* ------------------------------------------------------------------------- */

static void foc_outer_step(void)
{
  float speed_measured_rpm;
  float delta;

  if (s_enc_valid != 0U)
  {
    delta = s_mech_angle_rad - s_speed_last_angle;
    s_speed_last_angle = s_mech_angle_rad;

    speed_measured_rpm = (delta / FOC_OUTER_DT_S) * FOC_RAD_S_TO_RPM;
    s_speed_rpm += FOC_SPEED_FILTER * (speed_measured_rpm - s_speed_rpm);
  }

  if (s_mode == FOC_MODE_SPEED)
  {
    float error = s_target_speed_rpm - s_speed_rpm;
    float iq;

    s_speed_int += FOC_SPEED_KI * error * FOC_OUTER_DT_S;
    s_speed_int = foc_clamp(s_speed_int, -s_current_limit, s_current_limit);

    iq = (FOC_SPEED_KP * error) + s_speed_int;
    s_iq_ref = foc_clamp(iq, -s_current_limit, s_current_limit);
  }
  else if (s_mode == FOC_MODE_POS)
  {
    float error = s_target_pos_deg - s_position_deg;
    float target_speed;
    float iq;

    /* Shortest path, so POS 359 and POS -1 are the same point. */
    error = fmodf(error + 180.0f, 360.0f) - 180.0f;

    target_speed = FOC_POS_KP * error;
    target_speed = foc_clamp(target_speed,
                             -FOC_POS_SPEED_LIMIT_RPM,
                             FOC_POS_SPEED_LIMIT_RPM);

    error = target_speed - s_speed_rpm;
    s_speed_int += FOC_SPEED_KI * error * FOC_OUTER_DT_S;
    s_speed_int = foc_clamp(s_speed_int, -s_current_limit, s_current_limit);

    iq = (FOC_SPEED_KP * error) + s_speed_int;
    s_iq_ref = foc_clamp(iq, -s_current_limit, s_current_limit);
  }
}

/* ------------------------------------------------------------------------- */
/* Current loop (20 kHz)                                                     */
/* ------------------------------------------------------------------------- */

static void foc_current_loop(float theta, float id_ref, float iq_ref)
{
  float sin_theta;
  float cos_theta;
  float i_alpha;
  float i_beta;
  float id;
  float iq;
  float error_d;
  float error_q;
  float voltage_limit;
  float vd;
  float vq;
  float vmag;
  float v_alpha;
  float v_beta;
  float va;
  float vb;
  float vc;
  float vmin;
  float vmax;
  float vzero;
  float da;
  float db;
  float dc;
  uint32_t ccr1;
  uint32_t ccr2;
  uint32_t ccr3;

  iq_ref = foc_clamp(iq_ref, -s_current_limit, s_current_limit);
  id_ref = foc_clamp(id_ref, -s_current_limit, s_current_limit);
  s_theta_used = theta;

  sin_theta = sinf(theta);
  cos_theta = cosf(theta);

  /* Clarke: ia + ib + ic = 0. */
  i_alpha = s_ia;
  i_beta = (s_ia + (2.0f * s_ib)) * FOC_INV_SQRT3;

  /* Park: rotor angle theta is the d-axis angle. */
  id = (i_alpha * cos_theta) + (i_beta * sin_theta);
  iq = (-i_alpha * sin_theta) + (i_beta * cos_theta);
  s_id = id;
  s_iq = iq;

  error_d = id_ref - id;
  error_q = iq_ref - iq;

  s_current_int_d += FOC_CURRENT_KI * error_d * FOC_CONTROL_DT_S;
  s_current_int_q += FOC_CURRENT_KI * error_q * FOC_CONTROL_DT_S;

  voltage_limit = s_vbus * FOC_VOLTAGE_LIMIT_RATIO;
  s_current_int_d = foc_clamp(s_current_int_d, -voltage_limit, voltage_limit);
  s_current_int_q = foc_clamp(s_current_int_q, -voltage_limit, voltage_limit);

  vd = (FOC_CURRENT_KP * error_d) + s_current_int_d;
  vq = (FOC_CURRENT_KP * error_q) + s_current_int_q;

  vmag = sqrtf((vd * vd) + (vq * vq));
  if (vmag > voltage_limit)
  {
    vd *= voltage_limit / vmag;
    vq *= voltage_limit / vmag;
  }

  s_iq_ref = iq_ref;
  s_vd = vd;
  s_vq = vq;

  /* Inverse Park. */
  v_alpha = (vd * cos_theta) - (vq * sin_theta);
  v_beta = (vd * sin_theta) + (vq * cos_theta);

  /* Inverse Clarke: phase-to-neutral voltages. */
  va = v_alpha;
  vb = (-0.5f * v_alpha) + (FOC_SQRT3_OVER_2 * v_beta);
  vc = (-0.5f * v_alpha) - (FOC_SQRT3_OVER_2 * v_beta);

  /* SVPWM: min/max zero-sequence injection. */
  vmin = va;
  if (vb < vmin) { vmin = vb; }
  if (vc < vmin) { vmin = vc; }

  vmax = va;
  if (vb > vmax) { vmax = vb; }
  if (vc > vmax) { vmax = vc; }

  vzero = -0.5f * (vmin + vmax);
  va += vzero;
  vb += vzero;
  vc += vzero;

  da = 0.5f + (va / s_vbus);
  db = 0.5f + (vb / s_vbus);
  dc = 0.5f + (vc / s_vbus);

  da = foc_clamp(da, FOC_DUTY_MIN, FOC_DUTY_MAX);
  db = foc_clamp(db, FOC_DUTY_MIN, FOC_DUTY_MAX);
  dc = foc_clamp(dc, FOC_DUTY_MIN, FOC_DUTY_MAX);

  s_duty[0] = da;
  s_duty[1] = db;
  s_duty[2] = dc;

  ccr1 = (uint32_t)((da * (float)FOC_TIM_ARR) + 0.5f);
  ccr2 = (uint32_t)((db * (float)FOC_TIM_ARR) + 0.5f);
  ccr3 = (uint32_t)((dc * (float)FOC_TIM_ARR) + 0.5f);

  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, ccr1);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, ccr2);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, ccr3);
}

static void foc_current_loop_isr(void)
{
  uint16_t raw_a;
  uint16_t raw_b;
  uint16_t raw_c;
  uint8_t  closed_loop_fault = 0U;

  raw_a = HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_1);
  raw_b = HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_2);
  raw_c = HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_3);

  s_isr_count++;
  foc_update_encoder();
  foc_update_currents(raw_a, raw_b, raw_c);

  /* Calibration is allowed while the encoder is unavailable. */
  if (s_mode == FOC_MODE_CAL)
  {
    foc_calibration_step(raw_a, raw_b, raw_c);
    return;
  }

  /* Encoder CRC supervision for all encoder-dependent modes. */
  if (s_enc_error_count > FOC_ENC_ERROR_LIMIT)
  {
    if ((s_mode == FOC_MODE_TORQUE) ||
        (s_mode == FOC_MODE_SPEED) ||
        (s_mode == FOC_MODE_POS) ||
        (s_mode == FOC_MODE_ALIGN))
    {
      closed_loop_fault = 1U;
    }
  }

  if (closed_loop_fault != 0U)
  {
    s_aligned = 0U;
    foc_stop_from_isr();
    return;
  }

  if (++s_outer_count >= FOC_OUTER_DIVIDER)
  {
    s_outer_count = 0U;
    foc_outer_step();
  }

  switch (s_mode)
  {
    case FOC_MODE_STOP:
      break;

    case FOC_MODE_OPEN:
      s_open_angle_rad += FOC_TWO_PI * s_open_hz * FOC_CONTROL_DT_S;
      while (s_open_angle_rad >= FOC_TWO_PI)
      {
        s_open_angle_rad -= FOC_TWO_PI;
      }
      foc_current_loop(s_open_angle_rad, 0.0f, s_iq_ref);
      break;

    case FOC_MODE_TORQUE:
      foc_current_loop(s_elec_angle_rad + s_elec_offset_rad,
                       0.0f, s_iq_ref);
      break;

    case FOC_MODE_SPEED:
    case FOC_MODE_POS:
      foc_current_loop(s_elec_angle_rad + s_elec_offset_rad,
                       0.0f, s_iq_ref);
      break;

    case FOC_MODE_ALIGN:
      s_align_ticks++;
      if (s_align_ticks >= (uint32_t)(FOC_ALIGN_TIME_S * FOC_PWM_FREQ_HZ))
      {
        if (s_enc_valid != 0U)
        {
          /* The rotor is now on the d-axis; make this position zero. */
          s_mech_angle_rad = 0.0f;
          s_elec_angle_rad = 0.0f;
          s_elec_offset_rad = 0.0f;
          s_position_deg = 0.0f;
          s_speed_last_angle = 0.0f;
          s_speed_rpm = 0.0f;
          s_aligned = 1U;
          s_align_ticks = 0U;
          foc_stop_from_isr();
        }
        else
        {
          s_align_ticks = 0U;
          s_aligned = 0U;
          foc_stop_from_isr();
        }
      }
      else
      {
        foc_current_loop(0.0f, FOC_ALIGN_CURRENT_A, 0.0f);
      }
      break;

    case FOC_MODE_CAL:
    default:
      break;
  }
}

/* ------------------------------------------------------------------------- */
/* Public state transitions                                                  */
/* ------------------------------------------------------------------------- */

uint8_t FOC_StartCalibration(void)
{
  uint32_t primask = foc_enter_critical();

  if (s_mode != FOC_MODE_STOP)
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  s_mode = FOC_MODE_CAL;
  s_calibrated = 0U;
  s_cal_count = 0U;
  s_cal_sum_a = 0U;
  s_cal_sum_b = 0U;
  s_cal_sum_c = 0U;
  s_iq_ref = 0.0f;
  foc_reset_pi();

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_StartAlign(void)
{
  uint32_t primask = foc_enter_critical();

  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  foc_reset_pi();
  s_iq_ref = 0.0f;
  s_align_ticks = 0U;
  s_aligned = 0U;
  s_mode = FOC_MODE_ALIGN;
  __HAL_TIM_MOE_ENABLE(&htim1);

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_StartOpen(float electrical_hz, float current_a)
{
  uint32_t primask;

  if ((electrical_hz < 0.1f) || (electrical_hz > FOC_OPEN_MAX_HZ) ||
      (current_a < FOC_OPEN_CURRENT_MIN_A) ||
      (current_a > s_current_limit))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode == FOC_MODE_OPEN)
  {
    /* Live update while already running in the same mode. */
    s_open_hz = electrical_hz;
    s_iq_ref = current_a;
    foc_exit_critical(primask);
    return 1U;
  }
  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  foc_reset_pi();
  s_open_hz = electrical_hz;
  s_iq_ref = current_a;
  s_target_speed_rpm = 0.0f;
  s_target_pos_deg = 0.0f;
  s_open_angle_rad = (s_enc_valid != 0U)
                       ? (s_elec_angle_rad + s_elec_offset_rad)
                       : 0.0f;
  s_mode = FOC_MODE_OPEN;
  __HAL_TIM_MOE_ENABLE(&htim1);

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_StartTorque(float current_a)
{
  uint32_t primask;

  if ((current_a < -s_current_limit) || (current_a > s_current_limit))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode == FOC_MODE_TORQUE)
  {
    /* Live torque update: keep the current-loop state intact. */
    s_iq_ref = current_a;
    foc_exit_critical(primask);
    return 1U;
  }
  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U) ||
      (s_aligned == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  foc_reset_pi();
  s_iq_ref = current_a;
  s_speed_int = 0.0f;
  s_target_speed_rpm = 0.0f;
  s_target_pos_deg = 0.0f;
  s_mode = FOC_MODE_TORQUE;
  __HAL_TIM_MOE_ENABLE(&htim1);

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_StartSpeed(float rpm)
{
  uint32_t primask;

  if ((rpm < -FOC_SPEED_REF_MAX_RPM) || (rpm > FOC_SPEED_REF_MAX_RPM))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode == FOC_MODE_SPEED)
  {
    /* Live speed-target update: keep the speed PI integrator running. */
    s_target_speed_rpm = rpm;
    foc_exit_critical(primask);
    return 1U;
  }
  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U) ||
      (s_aligned == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  foc_reset_pi();
  s_target_speed_rpm = rpm;
  s_target_pos_deg = 0.0f;
  s_iq_ref = 0.0f;
  s_speed_last_angle = s_mech_angle_rad;
  s_mode = FOC_MODE_SPEED;
  __HAL_TIM_MOE_ENABLE(&htim1);

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_StartPosition(float degrees)
{
  uint32_t primask;

  if ((degrees < -36000.0f) || (degrees > 36000.0f))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode == FOC_MODE_POS)
  {
    /* Live position-target update without restarting the motor. */
    s_target_pos_deg = degrees;
    foc_exit_critical(primask);
    return 1U;
  }
  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U) ||
      (s_aligned == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }

  foc_force_moe_off();
  foc_reset_pi();
  s_target_pos_deg = degrees;
  s_target_speed_rpm = 0.0f;
  s_iq_ref = 0.0f;
  s_speed_last_angle = s_mech_angle_rad;
  s_mode = FOC_MODE_POS;
  __HAL_TIM_MOE_ENABLE(&htim1);

  foc_exit_critical(primask);
  return 1U;
}

void FOC_Stop(void)
{
  uint32_t primask = foc_enter_critical();

  foc_stop_from_isr();
  foc_reset_pi();
  /* STOP intentionally keeps a previously found alignment. */

  foc_exit_critical(primask);
}

uint8_t FOC_SetDirection(int8_t direction)
{
  uint32_t primask;

  if ((direction != 1) && (direction != -1))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode != FOC_MODE_STOP)
  {
    foc_exit_critical(primask);
    return 0U;
  }

  s_direction = direction;
  s_mech_angle_rad = 0.0f;
  s_elec_angle_rad = 0.0f;
  s_elec_offset_rad = 0.0f;
  s_position_deg = 0.0f;
  s_speed_last_angle = 0.0f;
  s_speed_rpm = 0.0f;
  s_aligned = 0U;

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_SetPolePairs(uint8_t pole_pairs)
{
  uint32_t primask;

  if ((pole_pairs == 0U) || (pole_pairs > FOC_POLE_PAIRS_MAX))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode != FOC_MODE_STOP)
  {
    foc_exit_critical(primask);
    return 0U;
  }

  s_pole_pairs = pole_pairs;
  s_mech_angle_rad = 0.0f;
  s_elec_angle_rad = 0.0f;
  s_elec_offset_rad = 0.0f;
  s_position_deg = 0.0f;
  s_speed_last_angle = 0.0f;
  s_speed_rpm = 0.0f;
  s_aligned = 0U;

  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_SetCurrentLimit(float current_a)
{
  uint32_t primask;

  if ((current_a < 0.05f) || (current_a > FOC_CURRENT_LIMIT_MAX_A))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  s_current_limit = current_a;
  if (s_iq_ref > current_a)  { s_iq_ref = current_a; }
  if (s_iq_ref < -current_a) { s_iq_ref = -current_a; }
  s_speed_int = foc_clamp(s_speed_int, -current_a, current_a);
  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_SetVbus(float volts)
{
  uint32_t primask;

  if ((volts < FOC_VBUS_MIN_V) || (volts > FOC_VBUS_MAX_V))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if (s_mode != FOC_MODE_STOP)
  {
    foc_exit_critical(primask);
    return 0U;
  }
  s_vbus = volts;
  foc_exit_critical(primask);
  return 1U;
}

uint8_t FOC_SetElectricalOffset(float degrees)
{
  uint32_t primask;

  if ((degrees < -180.0f) || (degrees > 180.0f))
  {
    return 0U;
  }

  primask = foc_enter_critical();
  if ((s_mode != FOC_MODE_STOP) || (s_calibrated == 0U))
  {
    foc_exit_critical(primask);
    return 0U;
  }
  s_elec_offset_rad = degrees * FOC_DEG_TO_RAD;
  s_aligned = 1U;
  foc_exit_critical(primask);
  return 1U;
}

/* ------------------------------------------------------------------------- */
/* Init and interrupt callback                                               */
/* ------------------------------------------------------------------------- */

void FOC_Init(void)
{
  uint32_t wait_ms;

  MT6701_Init();

  s_mode = FOC_MODE_STOP;
  s_calibrated = 0U;
  s_aligned = 0U;
  s_enc_valid = 0U;
  s_enc_status = 0U;
  s_enc_error_count = 0U;
  s_have_last_raw = 0U;
  s_isr_count = 0U;
  s_outer_count = 0U;

  s_mech_angle_rad = 0.0f;
  s_elec_angle_rad = 0.0f;
  s_elec_offset_rad = 0.0f;
  s_position_deg = 0.0f;
  s_speed_rpm = 0.0f;
  s_speed_last_angle = 0.0f;

  s_ia = 0.0f;
  s_ib = 0.0f;
  s_ic = 0.0f;
  s_id = 0.0f;
  s_iq = 0.0f;
  s_iq_ref = 0.0f;

  s_offset_a = 2048.0f;
  s_offset_b = 2048.0f;
  s_offset_c = 2048.0f;
  s_cal_count = 0U;
  s_cal_sum_a = 0U;
  s_cal_sum_b = 0U;
  s_cal_sum_c = 0U;

  s_vbus = FOC_VBUS_DEFAULT_V;
  s_current_limit = FOC_CURRENT_LIMIT_DEFAULT_A;
  s_pole_pairs = FOC_POLE_PAIRS_DEFAULT;
  s_direction = 1;

  s_target_speed_rpm = 0.0f;
  s_target_pos_deg = 0.0f;
  s_open_hz = 0.0f;
  s_open_angle_rad = 0.0f;
  s_align_ticks = 0U;

  s_current_int_d = 0.0f;
  s_current_int_q = 0.0f;
  s_speed_int = 0.0f;
  s_duty[0] = 0.0f;
  s_duty[1] = 0.0f;
  s_duty[2] = 0.0f;

  /* Make sure the ADC trigger sits in the low-side conduction window. */
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, FOC_ADC_TRIGGER_CCR);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0U);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, 0U);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, 0U);

  /* Start the timer and CH4 (no pin), then gate all power outputs off. */
  if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4) != HAL_OK)
  {
    Error_Handler();
  }
  __HAL_TIM_MOE_DISABLE(&htim1);

  /* Enable the three complementary channels while MOE is still off. */
  htim1.Instance->CCER |= (TIM_CCER_CC1E | TIM_CCER_CC1NE |
                           TIM_CCER_CC2E | TIM_CCER_CC2NE |
                           TIM_CCER_CC3E | TIM_CCER_CC3NE);
  __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_1);
  __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_2);
  __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_3);

  /* Calibrate the three current-sense zero offsets with the bridge off. */
  (void)FOC_StartCalibration();
  __HAL_ADC_CLEAR_FLAG(&hadc1, ADC_FLAG_JEOC | ADC_FLAG_JSTRT);
  if (HAL_ADCEx_InjectedStart_IT(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  for (wait_ms = 0U;
       (wait_ms < 200U) && (s_mode == FOC_MODE_CAL);
       wait_ms++)
  {
    HAL_Delay(1U);
  }

  if (s_mode == FOC_MODE_CAL)
  {
    uint32_t primask = foc_enter_critical();
    s_mode = FOC_MODE_STOP;
    s_calibrated = 0U;
    foc_exit_critical(primask);
  }
}

void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *hadc)
{
  if ((hadc != NULL) && (hadc->Instance == ADC1))
  {
    foc_current_loop_isr();
  }
}

/* ------------------------------------------------------------------------- */
/* Read-only accessors                                                       */
/* ------------------------------------------------------------------------- */

FocMode FOC_GetMode(void)
{
  return s_mode;
}

const char *FOC_ModeName(FocMode mode)
{
  switch (mode)
  {
    case FOC_MODE_STOP:   return "STOP";
    case FOC_MODE_CAL:    return "CAL";
    case FOC_MODE_ALIGN:  return "ALIGN";
    case FOC_MODE_OPEN:   return "OPEN";
    case FOC_MODE_TORQUE: return "TORQUE";
    case FOC_MODE_SPEED:  return "SPEED";
    case FOC_MODE_POS:    return "POS";
    default:              return "?";
  }
}

uint8_t FOC_IsCalibrated(void)
{
  return s_calibrated;
}

uint8_t FOC_IsAligned(void)
{
  return s_aligned;
}

uint8_t FOC_IsEncoderValid(void)
{
  return s_enc_valid;
}

uint8_t FOC_GetEncoderStatus(void)
{
  return s_enc_status;
}

uint32_t FOC_GetIsrCount(void)
{
  return s_isr_count;
}

float FOC_GetCurrent(uint8_t phase)
{
  if (phase == 0U) { return s_ia; }
  if (phase == 1U) { return s_ib; }
  return s_ic;
}

float FOC_GetId(void)
{
  return s_id;
}

float FOC_GetIq(void)
{
  return s_iq;
}

float FOC_GetIqRef(void)
{
  return s_iq_ref;
}

float FOC_GetTargetCurrent(void)
{
  return s_iq_ref;
}

float FOC_GetVd(void)
{
  return s_vd;
}

float FOC_GetVq(void)
{
  return s_vq;
}

float FOC_GetElectricalAngleDeg(void)
{
  float degrees = s_theta_used * FOC_RAD_TO_DEG;

  while (degrees < 0.0f)
  {
    degrees += 360.0f;
  }
  while (degrees >= 360.0f)
  {
    degrees -= 360.0f;
  }
  return degrees;
}

float FOC_GetTarget(void)
{
  switch (s_mode)
  {
    case FOC_MODE_OPEN:   return s_open_hz;
    case FOC_MODE_TORQUE: return s_iq_ref;
    case FOC_MODE_SPEED:  return s_target_speed_rpm;
    case FOC_MODE_POS:    return s_target_pos_deg;
    default:              return 0.0f;
  }
}

float FOC_GetSpeedRpm(void)
{
  return s_speed_rpm;
}

float FOC_GetPositionDeg(void)
{
  return s_position_deg;
}

float FOC_GetTargetSpeedRpm(void)
{
  return s_target_speed_rpm;
}

float FOC_GetTargetPositionDeg(void)
{
  return s_target_pos_deg;
}

float FOC_GetVbus(void)
{
  return s_vbus;
}

float FOC_GetCurrentLimit(void)
{
  return s_current_limit;
}

float FOC_GetElectricalOffsetDeg(void)
{
  return s_elec_offset_rad * FOC_RAD_TO_DEG;
}

float FOC_GetDuty(uint8_t phase)
{
  if (phase > 2U)
  {
    return 0.0f;
  }
  return s_duty[phase];
}

uint8_t FOC_GetPolePairs(void)
{
  return s_pole_pairs;
}

int8_t FOC_GetDirection(void)
{
  return s_direction;
}
