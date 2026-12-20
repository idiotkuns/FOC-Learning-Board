/**
  ******************************************************************************
  * @file    jdy31_led.c
  * @brief   JDY-31 Bluetooth SPP module on USART2 -> two onboard LED control.
  *
  * The JDY-31 is a transparent SPP-UART bridge. ASCII commands sent from the
  * phone are forwarded to USART2 and parsed here. Replies go back through
  * USART2 to the phone.
  *
  * Onboard LED wiring (from the schematic):
  *   LED1: PB1, active low  (+3.3V -> 1k -> LED -> PB1)
  *   LED2: PC5, active low  (+3.3V -> 1k -> LED -> PC5)
  *
  * Supported commands (case-insensitive, spaces optional, CR/LF terminated):
  *   LED1ON, LED1OFF, LED1TOGGLE
  *   LED2ON, LED2OFF, LED2TOGGLE
  *   LED1BLINK <ms>, LED2BLINK <ms>  (0 stops blinking)
  *   LEDON, LEDOFF, LEDTOGGLE        (both LEDs)
  *   LEDBLINK <ms>                   (both LEDs)
  *   LED1, LED2, STATUS, HELP / ?
  *
  * Examples: "led1on", "LED1 ON", "led2off", "led1blink 500".
  * The parser is non-blocking on receive (zero-timeout polling); blink timing
  * uses HAL_GetTick(), so no blocking delay loop is used.
  ******************************************************************************
  */
#include "jdy31_led.h"
#include "foc_cli.h"
#include "uart_tx.h"

#include <stdio.h>
#include <string.h>

#define JDY31_BLINK_MIN_MS         20U
#define JDY31_BLINK_MAX_MS         60000U
#define JDY31_RX_RING_SIZE         256U
#define JDY31_TX_RING_SIZE         1024U

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t pin;
  uint8_t on;
  uint32_t blink_ms;
  uint32_t blink_last_tick;
} JdyLed;

static UART_HandleTypeDef *s_huart = NULL;
static char     s_line[JDY31_CMD_MAX_LEN];
static uint8_t  s_line_len = 0U;
static uint8_t  s_line_overflow = 0U;
static JdyLed   s_led1;
static JdyLed   s_led2;

/* USART2 is received one byte at a time by interrupt.  The ring buffer lets
 * the main loop transmit 100 Hz telemetry without losing incoming commands. */
static uint8_t           s_rx_byte = 0U;
static volatile uint8_t  s_rx_ring[JDY31_RX_RING_SIZE];
static volatile uint16_t s_rx_head = 0U;
static volatile uint16_t s_rx_tail = 0U;
static volatile uint8_t  s_rx_overflow = 0U;

/* Interrupt-driven TX ring; keeps telemetry and replies independent. */
static uint8_t      s_tx_ring[JDY31_TX_RING_SIZE];
static UartTxChannel s_tx;

/* ------------------------------------------------------------------------- */
/* Low-level LED helpers                                                     */
/* ------------------------------------------------------------------------- */

static void led_write(const JdyLed *led, uint8_t on)
{
  GPIO_PinState level;

#if (JDY31_LED_ACTIVE_LOW != 0U)
  level = (on != 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET;
#else
  level = (on != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
#endif

  HAL_GPIO_WritePin(led->port, led->pin, level);
}

static void stop_blink(JdyLed *led)
{
  led->blink_ms = 0U;
  led->blink_last_tick = 0U;
}

static void set_static_state(JdyLed *led, uint8_t on)
{
  stop_blink(led);
  led->on = (uint8_t)((on != 0U) ? 1U : 0U);
  led_write(led, led->on);
}

/* ------------------------------------------------------------------------- */
/* UART / string helpers                                                     */
/* ------------------------------------------------------------------------- */

void JDY31_SendText(const char *text)
{
  if ((s_huart == NULL) || (text == NULL))
  {
    return;
  }

  (void)UART_TX_SendWait(&s_tx, (const uint8_t *)text,
                         (uint16_t)strlen(text), 500U);
}

void JDY31_SendBytes(const uint8_t *data, uint16_t length)
{
  if ((s_huart == NULL) || (data == NULL) || (length == 0U))
  {
    return;
  }

  (void)UART_TX_SendWait(&s_tx, data, length, 500U);
}

uint8_t JDY31_TrySendBytes(const uint8_t *data, uint16_t length)
{
  if ((s_huart == NULL) || (data == NULL) || (length == 0U))
  {
    return 0U;
  }

  return UART_TX_TrySend(&s_tx, data, length);
}

static void send_text(const char *text)
{
  JDY31_SendText(text);
}

static void uart_rx_start(void)
{
  if (s_huart != NULL)
  {
    (void)HAL_UART_Receive_IT(s_huart, &s_rx_byte, 1U);
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  uint16_t next;

  if ((huart == NULL) || (huart != s_huart))
  {
    return;
  }

  next = (uint16_t)((s_rx_head + 1U) % JDY31_RX_RING_SIZE);
  if (next != s_rx_tail)
  {
    s_rx_ring[s_rx_head] = s_rx_byte;
    s_rx_head = next;
  }
  else
  {
    s_rx_overflow = 1U;
  }

  uart_rx_start();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart == NULL)
  {
    return;
  }

  UART_TX_Error(huart);

  if (huart != s_huart)
  {
    return;
  }

  __HAL_UART_CLEAR_OREFLAG(huart);
  uart_rx_start();
}

static void compact_upper(char *line)
{
  char *read = line;
  char *write = line;
  char c;

  while (*read != '\0')
  {
    c = *read++;
    if ((c == ' ') || (c == '\t'))
    {
      continue;
    }
    if ((c >= 'a') && (c <= 'z'))
    {
      c = (char)(c - ('a' - 'A'));
    }
    *write++ = c;
  }
  *write = '\0';
}

static uint8_t parse_u32(const char *text, uint32_t max_value, uint32_t *value)
{
  uint32_t result = 0U;
  uint32_t digit;

  if (*text == '\0')
  {
    return 0U;
  }

  while (*text != '\0')
  {
    if ((*text < '0') || (*text > '9'))
    {
      return 0U;
    }

    digit = (uint32_t)(*text - '0');
    if (result > ((max_value - digit) / 10U))
    {
      return 0U;
    }
    result = (result * 10U) + digit;
    text++;
  }

  *value = result;
  return 1U;
}

/* ------------------------------------------------------------------------- */
/* Replies                                                                   */
/* ------------------------------------------------------------------------- */

static void reply_help(void)
{
  send_text("\r\nJDY-31 LED CONTROL\r\n");
  send_text(" LED1ON  LED1OFF  LED1TOGGLE\r\n");
  send_text(" LED2ON  LED2OFF  LED2TOGGLE\r\n");
  send_text(" LED1BLINK <ms>  LED2BLINK <ms>\r\n");
  send_text(" LEDON  LEDOFF  LEDTOGGLE  LEDBLINK <ms>\r\n");
  send_text(" LED1  LED2  STATUS  HELP / ?\r\n");
  send_text(" FOC ...  (send FOC HELP for motor control)\r\n");
}

static void reply_led(const JdyLed *led, const char *name)
{
  send_text("OK ");
  send_text(name);
  send_text((led->on != 0U) ? " ON\r\n" : " OFF\r\n");
}

static void reply_blink(const char *name, uint32_t ms)
{
  char buffer[48];

  (void)snprintf(buffer, sizeof(buffer), "OK %s BLINK %lu\r\n",
                 name, (unsigned long)ms);
  send_text(buffer);
}

static void reply_state(const JdyLed *led, const char *name)
{
  char buffer[48];

  (void)snprintf(buffer, sizeof(buffer), "STATE %s=%s BLINK=%lu\r\n",
                 name,
                 (led->on != 0U) ? "ON" : "OFF",
                 (unsigned long)led->blink_ms);
  send_text(buffer);
}

static void reply_state_both(void)
{
  char buffer[96];

  (void)snprintf(buffer, sizeof(buffer),
                 "STATE LED1=%s BLINK=%lu LED2=%s BLINK=%lu\r\n",
                 (s_led1.on != 0U) ? "ON" : "OFF",
                 (unsigned long)s_led1.blink_ms,
                 (s_led2.on != 0U) ? "ON" : "OFF",
                 (unsigned long)s_led2.blink_ms);
  send_text(buffer);
}

/* ------------------------------------------------------------------------- */
/* Command handlers                                                          */
/* ------------------------------------------------------------------------- */

static void set_led(JdyLed *led, const char *name, uint8_t on)
{
  set_static_state(led, on);
  reply_led(led, name);
}

static void toggle_led(JdyLed *led, const char *name)
{
  set_led(led, name, (uint8_t)((led->on == 0U) ? 1U : 0U));
}

static void start_blink(JdyLed *led, const char *name, uint32_t ms)
{
  if (ms == 0U)
  {
    stop_blink(led);
    reply_blink(name, 0U);
    return;
  }

  if (ms < JDY31_BLINK_MIN_MS)
  {
    send_text("ERR ARG\r\n");
    return;
  }

  led->blink_ms = ms;
  led->blink_last_tick = HAL_GetTick();
  led->on = 1U;
  led_write(led, 1U);
  reply_blink(name, ms);
}

static void set_both(uint8_t on)
{
  set_static_state(&s_led1, on);
  set_static_state(&s_led2, on);
  send_text("OK LED1 ");
  send_text((on != 0U) ? "ON" : "OFF");
  send_text(" LED2 ");
  send_text((on != 0U) ? "ON" : "OFF");
  send_text("\r\n");
}

static void toggle_both(void)
{
  uint8_t on1 = (uint8_t)((s_led1.on == 0U) ? 1U : 0U);
  uint8_t on2 = (uint8_t)((s_led2.on == 0U) ? 1U : 0U);

  set_static_state(&s_led1, on1);
  set_static_state(&s_led2, on2);
  send_text("OK LED1 ");
  send_text((on1 != 0U) ? "ON" : "OFF");
  send_text(" LED2 ");
  send_text((on2 != 0U) ? "ON" : "OFF");
  send_text("\r\n");
}

static void start_blink_both(uint32_t ms)
{
  if (ms == 0U)
  {
    stop_blink(&s_led1);
    stop_blink(&s_led2);
    send_text("OK LED1 BLINK 0 LED2 BLINK 0\r\n");
    return;
  }

  if (ms < JDY31_BLINK_MIN_MS)
  {
    send_text("ERR ARG\r\n");
    return;
  }

  s_led1.blink_ms = ms;
  s_led2.blink_ms = ms;
  s_led1.blink_last_tick = HAL_GetTick();
  s_led2.blink_last_tick = s_led1.blink_last_tick;
  s_led1.on = 1U;
  s_led2.on = 1U;
  led_write(&s_led1, 1U);
  led_write(&s_led2, 1U);

  {
    char buffer[64];
    (void)snprintf(buffer, sizeof(buffer),
                   "OK LED1 BLINK %lu LED2 BLINK %lu\r\n",
                   (unsigned long)ms, (unsigned long)ms);
    send_text(buffer);
  }
}

static void handle_command(char *line)
{
  uint32_t ms;
  const char *suffix;

  /* FOC commands are space-delimited; give them the untouched line. */
  if (FOC_CLI_Handle(line) != 0U)
  {
    return;
  }

  compact_upper(line);
  if (*line == '\0')
  {
    return;
  }

  if ((strcmp(line, "HELP") == 0) || (strcmp(line, "?") == 0))
  {
    reply_help();
  }
  else if (strcmp(line, "STATUS") == 0)
  {
    reply_state_both();
  }
  else if (strcmp(line, "LED") == 0)
  {
    reply_state_both();
  }
  else if (strcmp(line, "LED1") == 0)
  {
    reply_state(&s_led1, "LED1");
  }
  else if (strcmp(line, "LED2") == 0)
  {
    reply_state(&s_led2, "LED2");
  }
  else if (strcmp(line, "LED1ON") == 0)
  {
    set_led(&s_led1, "LED1", 1U);
  }
  else if (strcmp(line, "LED1OFF") == 0)
  {
    set_led(&s_led1, "LED1", 0U);
  }
  else if (strcmp(line, "LED1TOGGLE") == 0)
  {
    toggle_led(&s_led1, "LED1");
  }
  else if (strcmp(line, "LED2ON") == 0)
  {
    set_led(&s_led2, "LED2", 1U);
  }
  else if (strcmp(line, "LED2OFF") == 0)
  {
    set_led(&s_led2, "LED2", 0U);
  }
  else if (strcmp(line, "LED2TOGGLE") == 0)
  {
    toggle_led(&s_led2, "LED2");
  }
  else if (strcmp(line, "LEDON") == 0)
  {
    set_both(1U);
  }
  else if (strcmp(line, "LEDOFF") == 0)
  {
    set_both(0U);
  }
  else if (strcmp(line, "LEDTOGGLE") == 0)
  {
    toggle_both();
  }
  else if (strncmp(line, "LED1BLINK", 9U) == 0)
  {
    suffix = line + 9;
    if (parse_u32(suffix, JDY31_BLINK_MAX_MS, &ms) != 0U)
    {
      start_blink(&s_led1, "LED1", ms);
    }
    else
    {
      send_text("ERR ARG\r\n");
    }
  }
  else if (strncmp(line, "LED2BLINK", 9U) == 0)
  {
    suffix = line + 9;
    if (parse_u32(suffix, JDY31_BLINK_MAX_MS, &ms) != 0U)
    {
      start_blink(&s_led2, "LED2", ms);
    }
    else
    {
      send_text("ERR ARG\r\n");
    }
  }
  else if (strncmp(line, "LEDBLINK", 8U) == 0)
  {
    suffix = line + 8;
    if (parse_u32(suffix, JDY31_BLINK_MAX_MS, &ms) != 0U)
    {
      start_blink_both(ms);
    }
    else
    {
      send_text("ERR ARG\r\n");
    }
  }
  else
  {
    send_text("ERR UNKNOWN\r\n");
  }
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                */
/* ------------------------------------------------------------------------- */

void JDY31_Init(UART_HandleTypeDef *huart)
{
  s_huart = huart;
  s_line_len = 0U;
  s_line_overflow = 0U;
  s_rx_head = 0U;
  s_rx_tail = 0U;
  s_rx_overflow = 0U;

  UART_TX_Init(&s_tx, huart, s_tx_ring, (uint16_t)sizeof(s_tx_ring));

  s_led1.port = LED1_GPIO_Port;
  s_led1.pin = LED1_Pin;
  s_led1.on = 0U;
  s_led1.blink_ms = 0U;
  s_led1.blink_last_tick = 0U;

  s_led2.port = LED2_GPIO_Port;
  s_led2.pin = LED2_Pin;
  s_led2.on = 0U;
  s_led2.blink_ms = 0U;
  s_led2.blink_last_tick = 0U;

  led_write(&s_led1, 0U);
  led_write(&s_led2, 0U);

  uart_rx_start();
}

void JDY31_Poll(void)
{
  uint8_t ch;
  uint8_t count = 0U;
  uint32_t now;

  if (s_huart == NULL)
  {
    return;
  }

  while ((count < 64U) && (s_rx_tail != s_rx_head))
  {
    ch = s_rx_ring[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1U) % JDY31_RX_RING_SIZE);
    count++;

    if ((ch == '\r') || (ch == '\n'))
    {
      if (s_line_overflow != 0U)
      {
        send_text("ERR LONG\r\n");
        s_line_overflow = 0U;
        s_line_len = 0U;
      }
      else if (s_line_len != 0U)
      {
        s_line[s_line_len] = '\0';
        handle_command(s_line);
        s_line_len = 0U;
      }
    }
    else if ((ch == 0x08U) || (ch == 0x7FU))
    {
      if (s_line_len != 0U)
      {
        s_line_len--;
      }
    }
    else if ((ch >= 0x20U) && (ch <= 0x7EU))
    {
      if (s_line_len < (JDY31_CMD_MAX_LEN - 1U))
      {
        s_line[s_line_len] = (char)ch;
        s_line_len++;
      }
      else
      {
        s_line_overflow = 1U;
        s_line_len = 0U;
      }
    }
    else
    {
      /* Ignore other control bytes. */
    }
  }

  now = HAL_GetTick();

  if ((s_led1.blink_ms != 0U) &&
      ((uint32_t)(now - s_led1.blink_last_tick) >= s_led1.blink_ms))
  {
    s_led1.blink_last_tick = now;
    s_led1.on = (uint8_t)((s_led1.on == 0U) ? 1U : 0U);
    led_write(&s_led1, s_led1.on);
  }

  if ((s_led2.blink_ms != 0U) &&
      ((uint32_t)(now - s_led2.blink_last_tick) >= s_led2.blink_ms))
  {
    s_led2.blink_last_tick = now;
    s_led2.on = (uint8_t)((s_led2.on == 0U) ? 1U : 0U);
    led_write(&s_led2, s_led2.on);
  }
}

void JDY31_SetLed1(uint8_t on)
{
  set_static_state(&s_led1, on);
}

void JDY31_SetLed2(uint8_t on)
{
  set_static_state(&s_led2, on);
}

uint8_t JDY31_GetLed1State(void)
{
  return s_led1.on;
}

uint8_t JDY31_GetLed2State(void)
{
  return s_led2.on;
}
