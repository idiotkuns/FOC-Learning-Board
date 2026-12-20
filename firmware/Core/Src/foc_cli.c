/**
  ******************************************************************************
  * @file    foc_cli.c
  * @brief   Beginner-friendly ASCII commands for the FOC controller.
  *
  * Commands are line based, case-insensitive and use spaces as separators:
  *   FOC HELP
  *   FOC STATUS
  *   FOC CAL
  *   FOC ALIGN
  *   FOC OPEN <Hz> [A]
  *   FOC TORQUE <A>
  *   FOC SPEED <rpm>
  *   FOC POS <deg>
  *   FOC STOP
  *   FOC DIR 1|-1
  *   FOC PP <1-32>
  *   FOC LIMIT <A>
  *   FOC VBUS <V>
  *   FOC OFFSET <deg>
  *   FOC STREAM <0-200>   (0 stops the binary telemetry stream)
  *   FOC VOFA <0-1000>    (0 stops the USART1 JustFloat stream)
  *
  * The caller only invokes this parser for lines whose first token is "FOC".
  ******************************************************************************
  */
#include "foc_cli.h"
#include "foc.h"
#include "foc_config.h"
#include "foc_telemetry.h"
#include "jdy31_led.h"
#include "vofa.h"

#include <stdio.h>
#include <string.h>

/* Blocking wait limits for calibration and rotor alignment. */
#define FOC_CLI_CAL_TIMEOUT_MS      300U
#define FOC_CLI_ALIGN_TIMEOUT_MS    1500U
#define FOC_CLI_OPEN_DEFAULT_A      0.5f

static void cli_reply(const char *text)
{
  JDY31_SendText(text);
}

static void cli_reply_help(void)
{
  cli_reply("\r\nFOC COMMANDS\r\n");
  cli_reply(" FOC STATUS\r\n");
  cli_reply(" FOC CAL\r\n");
  cli_reply(" FOC ALIGN\r\n");
  cli_reply(" FOC OPEN <Hz> [A]\r\n");
  cli_reply(" FOC TORQUE <A>\r\n");
  cli_reply(" FOC SPEED <rpm>\r\n");
  cli_reply(" FOC POS <deg>\r\n");
  cli_reply(" FOC STOP\r\n");
  cli_reply(" FOC DIR 1|-1\r\n");
  cli_reply(" FOC PP <1-32>\r\n");
  cli_reply(" FOC LIMIT <A>\r\n");
  cli_reply(" FOC VBUS <V>\r\n");
  cli_reply(" FOC OFFSET <deg>\r\n");
  cli_reply(" FOC STREAM <0-200> (Hz, 0=off)\r\n");
  cli_reply(" FOC VOFA <0-1000> (Hz on USART1, 0=off)\r\n");
  cli_reply(" LIVE: repeat OPEN/TORQUE/SPEED/POS to change target\r\n");
  cli_reply(" Sequence: CAL, ALIGN, TORQUE/SPEED/POS/OPEN\r\n");
}

static void cli_reply_status(void)
{
  char buffer[160];
  float ia = FOC_GetCurrent(0U);
  float ib = FOC_GetCurrent(1U);
  float ic = FOC_GetCurrent(2U);

  (void)snprintf(buffer, sizeof(buffer),
                 "FOC MODE=%s CAL=%s ALIGN=%s\r\n",
                 FOC_ModeName(FOC_GetMode()),
                 (FOC_IsCalibrated() != 0U) ? "OK" : "NO",
                 (FOC_IsAligned() != 0U) ? "OK" : "NO");
  cli_reply(buffer);

  (void)snprintf(buffer, sizeof(buffer),
                 "ENC=%s MG=0x%X VBUS=%.2f LIMIT=%.2f PP=%u DIR=%d OFFSET=%.2f\r\n",
                 (FOC_IsEncoderValid() != 0U) ? "OK" : "ERR",
                 (unsigned int)FOC_GetEncoderStatus(),
                 FOC_GetVbus(),
                 FOC_GetCurrentLimit(),
                 (unsigned int)FOC_GetPolePairs(),
                 (int)FOC_GetDirection(),
                 FOC_GetElectricalOffsetDeg());
  cli_reply(buffer);

  (void)snprintf(buffer, sizeof(buffer),
                 "RPM=%.1f POS=%.2f IREF=%.2f ID=%.2f IQ=%.2f\r\n",
                 FOC_GetSpeedRpm(),
                 FOC_GetPositionDeg(),
                 FOC_GetIqRef(),
                 FOC_GetId(),
                 FOC_GetIq());
  cli_reply(buffer);

  (void)snprintf(buffer, sizeof(buffer),
                 "IA=%.2f IB=%.2f IC=%.2f DUTY=%.3f,%.3f,%.3f ISR=%lu\r\n",
                 ia, ib, ic,
                 FOC_GetDuty(0U), FOC_GetDuty(1U), FOC_GetDuty(2U),
                 (unsigned long)FOC_GetIsrCount());
  cli_reply(buffer);
}

static void cli_reply_start_error(uint8_t need_calibration,
                                  uint8_t need_alignment)
{
  if (FOC_GetMode() != FOC_MODE_STOP)
  {
    cli_reply("ERR BUSY\r\n");
  }
  else if ((need_calibration != 0U) && (FOC_IsCalibrated() == 0U))
  {
    cli_reply("ERR CALIBRATE\r\n");
  }
  else if ((need_alignment != 0U) && (FOC_IsAligned() == 0U))
  {
    cli_reply("ERR ALIGN\r\n");
  }
  else
  {
    cli_reply("ERR START\r\n");
  }
}

/* ------------------------------------------------------------------------- */
/* Small text/number parsers                                                 */
/* ------------------------------------------------------------------------- */

static const char *cli_next_token(const char *text, char *token,
                                  uint16_t token_size)
{
  uint16_t index = 0U;

  while ((*text == ' ') || (*text == '\t'))
  {
    text++;
  }
  if (*text == '\0')
  {
    return NULL;
  }

  while ((*text != '\0') && (*text != ' ') && (*text != '\t'))
  {
    if ((index + 1U) < token_size)
    {
      token[index] = *text;
      index++;
    }
    text++;
  }
  token[index] = '\0';
  return text;
}

static void cli_upper(char *text)
{
  while (*text != '\0')
  {
    if ((*text >= 'a') && (*text <= 'z'))
    {
      *text = (char)(*text - ('a' - 'A'));
    }
    text++;
  }
}

static uint8_t cli_parse_float(const char *text, float *value)
{
  float result = 0.0f;
  float fraction = 0.1f;
  uint8_t negative = 0U;
  uint8_t have_digit = 0U;

  if ((*text == '+') || (*text == '-'))
  {
    negative = (uint8_t)((*text == '-') ? 1U : 0U);
    text++;
  }

  while ((*text >= '0') && (*text <= '9'))
  {
    result = (result * 10.0f) + (float)(*text - '0');
    have_digit = 1U;
    text++;
  }

  if (*text == '.')
  {
    text++;
    while ((*text >= '0') && (*text <= '9'))
    {
      result += ((float)(*text - '0')) * fraction;
      fraction *= 0.1f;
      have_digit = 1U;
      text++;
    }
  }

  if ((have_digit == 0U) || (*text != '\0'))
  {
    return 0U;
  }

  *value = (negative != 0U) ? -result : result;
  return 1U;
}

static uint8_t cli_parse_i32(const char *text, int32_t *value)
{
  uint32_t result = 0U;
  uint8_t negative = 0U;
  uint8_t have_digit = 0U;

  if ((*text == '+') || (*text == '-'))
  {
    negative = (uint8_t)((*text == '-') ? 1U : 0U);
    text++;
  }

  while ((*text >= '0') && (*text <= '9'))
  {
    if (result > 214748364UL)
    {
      return 0U;
    }
    result = (result * 10U) + (uint32_t)(*text - '0');
    have_digit = 1U;
    text++;
  }

  if ((have_digit == 0U) || (*text != '\0') || (result > 2147483647UL))
  {
    return 0U;
  }

  *value = (negative != 0U) ? -(int32_t)result : (int32_t)result;
  return 1U;
}

/* ------------------------------------------------------------------------- */
/* Commands                                                                  */
/* ------------------------------------------------------------------------- */

static void cli_command_cal(void)
{
  uint32_t start_tick;

  if (FOC_StartCalibration() == 0U)
  {
    cli_reply("ERR BUSY\r\n");
    return;
  }

  start_tick = HAL_GetTick();
  while ((FOC_GetMode() == FOC_MODE_CAL) &&
         ((uint32_t)(HAL_GetTick() - start_tick) < FOC_CLI_CAL_TIMEOUT_MS))
  {
    HAL_Delay(1U);
  }

  if (FOC_GetMode() == FOC_MODE_CAL)
  {
    FOC_Stop();
    cli_reply("ERR CAL TIMEOUT\r\n");
  }
  else if (FOC_IsCalibrated() != 0U)
  {
    cli_reply("OK CAL\r\n");
  }
  else
  {
    cli_reply("ERR CAL RANGE\r\n");
  }
}

static void cli_command_align(void)
{
  uint32_t start_tick;

  if (FOC_StartAlign() == 0U)
  {
    cli_reply_start_error(1U, 0U);
    return;
  }

  start_tick = HAL_GetTick();
  while ((FOC_GetMode() == FOC_MODE_ALIGN) &&
         ((uint32_t)(HAL_GetTick() - start_tick) < FOC_CLI_ALIGN_TIMEOUT_MS))
  {
    HAL_Delay(1U);
  }

  if (FOC_GetMode() == FOC_MODE_ALIGN)
  {
    FOC_Stop();
    cli_reply("ERR ALIGN TIMEOUT\r\n");
  }
  else if (FOC_IsAligned() != 0U)
  {
    cli_reply("OK ALIGN\r\n");
  }
  else
  {
    cli_reply("ERR ENCODER\r\n");
  }
}

static void cli_command_open(const char *p)
{
  char token[32];
  float hz;
  float current = FOC_CLI_OPEN_DEFAULT_A;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &hz) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  p = cli_next_token(p, token, sizeof(token));
  if (p != NULL)
  {
    if (cli_parse_float(token, &current) == 0U)
    {
      cli_reply("ERR ARG\r\n");
      return;
    }
  }
  else if (current > FOC_GetCurrentLimit())
  {
    current = FOC_GetCurrentLimit();
  }

  if ((hz < 0.1f) || (hz > FOC_OPEN_MAX_HZ) ||
      (current < FOC_OPEN_CURRENT_MIN_A) ||
      (current > FOC_GetCurrentLimit()))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  if (FOC_StartOpen(hz, current) == 0U)
  {
    cli_reply_start_error(1U, 0U);
    return;
  }

  (void)snprintf(token, sizeof(token), "OK OPEN %.1f Hz %.2f A\r\n", hz, current);
  cli_reply(token);
}

static void cli_command_torque(const char *p)
{
  char token[32];
  char reply[64];
  float current;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &current) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if (FOC_StartTorque(current) == 0U)
  {
    cli_reply_start_error(1U, 1U);
    return;
  }

  (void)snprintf(reply, sizeof(reply), "OK TORQUE %.2f A\r\n", current);
  cli_reply(reply);
}

static void cli_command_speed(const char *p)
{
  char token[32];
  char reply[64];
  float rpm;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &rpm) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((rpm < -FOC_SPEED_REF_MAX_RPM) || (rpm > FOC_SPEED_REF_MAX_RPM))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  if (FOC_StartSpeed(rpm) == 0U)
  {
    cli_reply_start_error(1U, 1U);
    return;
  }

  (void)snprintf(reply, sizeof(reply), "OK SPEED %.1f rpm\r\n", rpm);
  cli_reply(reply);
}

static void cli_command_position(const char *p)
{
  char token[32];
  char reply[64];
  float degrees;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &degrees) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((degrees < -36000.0f) || (degrees > 36000.0f))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  if (FOC_StartPosition(degrees) == 0U)
  {
    cli_reply_start_error(1U, 1U);
    return;
  }

  (void)snprintf(reply, sizeof(reply), "OK POS %.2f deg\r\n", degrees);
  cli_reply(reply);
}

static void cli_command_dir(const char *p)
{
  char token[32];
  int32_t direction;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_i32(token, &direction) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((direction != 1) && (direction != -1))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  if (FOC_SetDirection((int8_t)direction) == 0U)
  {
    if (FOC_GetMode() != FOC_MODE_STOP)
    {
      cli_reply("ERR BUSY\r\n");
    }
    else
    {
      cli_reply("ERR RANGE\r\n");
    }
    return;
  }

  cli_reply("OK DIR (alignment required)\r\n");
}

static void cli_command_pp(const char *p)
{
  char token[32];
  int32_t pole_pairs;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_i32(token, &pole_pairs) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((pole_pairs < 1) || (pole_pairs > (int32_t)FOC_POLE_PAIRS_MAX))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  if (FOC_SetPolePairs((uint8_t)pole_pairs) == 0U)
  {
    if (FOC_GetMode() != FOC_MODE_STOP)
    {
      cli_reply("ERR BUSY\r\n");
    }
    else
    {
      cli_reply("ERR RANGE\r\n");
    }
    return;
  }

  cli_reply("OK PP (alignment required)\r\n");
}

static void cli_command_limit(const char *p)
{
  char token[32];
  float current;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &current) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if (FOC_SetCurrentLimit(current) == 0U)
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  cli_reply("OK LIMIT\r\n");
}

static void cli_command_vbus(const char *p)
{
  char token[32];
  float volts;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &volts) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if (FOC_SetVbus(volts) == 0U)
  {
    if (FOC_GetMode() != FOC_MODE_STOP)
    {
      cli_reply("ERR BUSY\r\n");
    }
    else
    {
      cli_reply("ERR RANGE\r\n");
    }
    return;
  }

  cli_reply("OK VBUS\r\n");
}

static void cli_command_offset(const char *p)
{
  char token[32];
  float degrees;

  p = cli_next_token(p, token, sizeof(token));
  if ((p == NULL) || (cli_parse_float(token, &degrees) == 0U))
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if (FOC_SetElectricalOffset(degrees) == 0U)
  {
    if (FOC_GetMode() != FOC_MODE_STOP)
    {
      cli_reply("ERR BUSY\r\n");
    }
    else if (FOC_IsCalibrated() == 0U)
    {
      cli_reply("ERR CALIBRATE\r\n");
    }
    else
    {
      cli_reply("ERR RANGE\r\n");
    }
    return;
  }

  cli_reply("OK OFFSET (closed-loop enabled)\r\n");
}

static void cli_command_stream(const char *p)
{
  char token[32];
  char buffer[48];
  float hz;

  p = cli_next_token(p, token, sizeof(token));
  if (p == NULL)
  {
    (void)snprintf(buffer, sizeof(buffer), "STREAM=%u HZ\r\n",
                   (unsigned int)FOC_Telemetry_GetRate());
    cli_reply(buffer);
    return;
  }

  if (cli_parse_float(token, &hz) == 0U)
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((hz < 0.0f) || (hz > (float)FOC_TELEMETRY_MAX_HZ))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  FOC_Telemetry_SetRate((uint16_t)(hz + 0.5f));
  (void)snprintf(buffer, sizeof(buffer), "OK STREAM %u HZ\r\n",
                 (unsigned int)FOC_Telemetry_GetRate());
  cli_reply(buffer);
}

static void cli_command_vofa(const char *p)
{
  char token[32];
  char buffer[48];
  float hz;

  p = cli_next_token(p, token, sizeof(token));
  if (p == NULL)
  {
    (void)snprintf(buffer, sizeof(buffer), "VOFA=%u HZ\r\n",
                   (unsigned int)VOFA_GetRate());
    cli_reply(buffer);
    return;
  }

  if (cli_parse_float(token, &hz) == 0U)
  {
    cli_reply("ERR ARG\r\n");
    return;
  }

  if ((hz < 0.0f) || (hz > (float)VOFA_MAX_HZ))
  {
    cli_reply("ERR RANGE\r\n");
    return;
  }

  VOFA_SetRate((uint16_t)(hz + 0.5f));
  (void)snprintf(buffer, sizeof(buffer), "OK VOFA %u HZ\r\n",
                 (unsigned int)VOFA_GetRate());
  cli_reply(buffer);
}

uint8_t FOC_CLI_Handle(const char *line)
{
  char token[32];
  const char *p = line;

  p = cli_next_token(p, token, sizeof(token));
  if (p == NULL)
  {
    return 0U;
  }

  cli_upper(token);
  if (strcmp(token, "FOC") != 0)
  {
    return 0U;
  }

  p = cli_next_token(p, token, sizeof(token));
  if (p == NULL)
  {
    cli_reply_help();
    return 1U;
  }

  cli_upper(token);

  if ((strcmp(token, "HELP") == 0) || (strcmp(token, "?") == 0))
  {
    cli_reply_help();
  }
  else if (strcmp(token, "STATUS") == 0)
  {
    cli_reply_status();
  }
  else if (strcmp(token, "CAL") == 0)
  {
    cli_command_cal();
  }
  else if (strcmp(token, "ALIGN") == 0)
  {
    cli_command_align();
  }
  else if (strcmp(token, "OPEN") == 0)
  {
    cli_command_open(p);
  }
  else if (strcmp(token, "TORQUE") == 0)
  {
    cli_command_torque(p);
  }
  else if (strcmp(token, "SPEED") == 0)
  {
    cli_command_speed(p);
  }
  else if (strcmp(token, "POS") == 0)
  {
    cli_command_position(p);
  }
  else if (strcmp(token, "STOP") == 0)
  {
    FOC_Stop();
    cli_reply("OK STOP\r\n");
  }
  else if (strcmp(token, "DIR") == 0)
  {
    cli_command_dir(p);
  }
  else if (strcmp(token, "PP") == 0)
  {
    cli_command_pp(p);
  }
  else if (strcmp(token, "LIMIT") == 0)
  {
    cli_command_limit(p);
  }
  else if (strcmp(token, "VBUS") == 0)
  {
    cli_command_vbus(p);
  }
  else if (strcmp(token, "OFFSET") == 0)
  {
    cli_command_offset(p);
  }
  else if (strcmp(token, "STREAM") == 0)
  {
    cli_command_stream(p);
  }
  else if (strcmp(token, "VOFA") == 0)
  {
    cli_command_vofa(p);
  }
  else
  {
    cli_reply("ERR UNKNOWN FOC COMMAND\r\n");
  }

  return 1U;
}
