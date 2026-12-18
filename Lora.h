#ifndef LORA_H
#define LORA_H

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "config.h"

// Sends an AT command to the LoRa module and waits until the
// expected reply appears or the timeout runs out
bool send_lora_cmd(const char *cmd, const char *expected, int timeout_ms) {
    uart_puts(LORA_UART, cmd);
    uart_puts(LORA_UART, "\r\n");

    // Collect the module's reply into a buffer
    char buf[160] = {0};
    int idx = 0;
    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);

    while (!time_reached(deadline)) {
        if (uart_is_readable(LORA_UART)) {
            char c = uart_getc(LORA_UART);
            if (idx < (int)sizeof(buf) - 1) {
                buf[idx++] = c;
                buf[idx] = '\0';
            }
            if (strstr(buf, expected) != NULL) {
                return true;
            }
        }
    }
    return false;
}

// Configures the module and joins the LoRaWAN network (OTAA)
bool join_lora(const char *appkey) {
    // first test the connection with a plain AT command
    if (!send_lora_cmd("AT", "OK", 2000)) {
        return false;
    }

    send_lora_cmd("AT+MODE=LWOTAA", "OK", 2000);

    char key_cmd[96];
    snprintf(key_cmd, sizeof(key_cmd), "AT+KEY=APPKEY,\"%s\"", appkey);
    send_lora_cmd(key_cmd, "OK", 2000);
    send_lora_cmd("AT+CLASS=A", "OK", 2000);
    send_lora_cmd("AT+PORT=8", "OK", 2000);

    // join only once at startup, retry up to 3 times if needed
    for (int i = 0; i < 3; i++) {
        if (send_lora_cmd("AT+JOIN", "Network joined", 20000)) {
            return true;
        }
    }
    return false;
}

// Sends a status message, only if the network was joined
void send_lora_status(bool lora_joined, const char *msg) {
    if (!lora_joined) {
        return;
    }
    char cmd[120];
    snprintf(cmd, sizeof(cmd), "AT+MSG=\"%s\"", msg);
    send_lora_cmd(cmd, "Done", 15000);
}

#endif