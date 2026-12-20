/**
  ******************************************************************************
  * @file    foc_cli.h
  * @brief   ASCII command interface for the FOC controller.
  ******************************************************************************
  */
#ifndef __FOC_CLI_H
#define __FOC_CLI_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
  * @brief Handle one complete command line received over the Bluetooth link.
  * @param line NUL-terminated line without CR/LF.
  * @retval 1 if the line was an FOC command (and a reply was sent)
  *         0 if the line is not an FOC command.
  */
uint8_t FOC_CLI_Handle(const char *line);

#ifdef __cplusplus
}
#endif

#endif /* __FOC_CLI_H */
