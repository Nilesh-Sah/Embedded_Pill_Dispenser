#ifndef DISPENSER_H
#define DISPENSER_H

#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "config.h"

// --- Piezo interrupt ---

// No global variable. The flag lives inside this function
// (function-scope static), and the ISR and the main code reach it
// through the returned pointer.
static volatile bool *pill_dropped_flag(void) {
    static volatile bool pill_has_dropped = false;
    return &pill_has_dropped;
}

// Interrupt service routine
void piezo_isr(uint gpio, uint32_t events) {
    if (gpio == PIEZO_PIN && (events & GPIO_IRQ_EDGE_FALL)) {
        *pill_dropped_flag() = true;
    }
}

// Start monitoring the piezo sensor
void start_piezo_detection(void) {
    *pill_dropped_flag() = false;
    gpio_set_irq_enabled(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, true);
}

// Stop monitoring the piezo sensor
void stop_piezo_detection(void) {
    gpio_set_irq_enabled(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, false);
}

// Handle successful pill detection
void sensed_a_pill(void) {
    printf("PILL DROPPED!\n");
}

// Handle unsuccessful pill detection
void no_pill_detected(void) {
    printf("NO PILL DETECTED!\n");
}

// --- Hardware initialization ---

// Sets up all pins, the piezo interrupt, UART and I2C
void init_hw(void) {
    stdio_init_all();

    // Motor pins as outputs, all off
    const uint motor_pins[4] = {MOTOR_IN1, MOTOR_IN2, MOTOR_IN3, MOTOR_IN4};
    for (int i = 0; i < 4; i++) {
        gpio_init(motor_pins[i]);
        gpio_set_dir(motor_pins[i], GPIO_OUT);
        gpio_put(motor_pins[i], 0);
    }

    // Sensors and buttons as inputs with pull-ups
    gpio_init(OPTO_PIN);
    gpio_set_dir(OPTO_PIN, GPIO_IN);
    gpio_pull_up(OPTO_PIN);

    gpio_init(PIEZO_PIN);
    gpio_set_dir(PIEZO_PIN, GPIO_IN);
    gpio_pull_up(PIEZO_PIN);

    // Register piezo interrupt callback
    gpio_set_irq_enabled_with_callback(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, true, piezo_isr);

    // Keep detection disabled until dispensing
    stop_piezo_detection();

    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, 0);

    gpio_init(BTN_CAL_PIN);
    gpio_set_dir(BTN_CAL_PIN, GPIO_IN);
    gpio_pull_up(BTN_CAL_PIN);

    gpio_init(BTN_START_PIN);
    gpio_set_dir(BTN_START_PIN, GPIO_IN);
    gpio_pull_up(BTN_START_PIN);

    // UART for the LoRa module
    uart_init(LORA_UART, 9600);
    gpio_set_function(LORA_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(LORA_RX_PIN, GPIO_FUNC_UART);

    // I2C for the EEPROM
    i2c_init(EEPROM_I2C, 100000);
    gpio_set_function(EEPROM_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(EEPROM_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(EEPROM_SDA_PIN);
    gpio_pull_up(EEPROM_SCL_PIN);
}

// Blinks the LED the given number of times
void blink_led(int times, int delay_ms) {
    for (int i = 0; i < times; i++) {
        gpio_put(LED_PIN, 1);
        sleep_ms(delay_ms);
        gpio_put(LED_PIN, 0);
        sleep_ms(delay_ms);
    }
}

// --- EEPROM ---

// Saves the pill count and the "turning" flag to the EEPROM
void write_eeprom_state(int dispensed, bool turning) {
    uint8_t buf[4];
    buf[0] = 0x00;
    buf[1] = (uint8_t)dispensed;
    buf[2] = turning ? 1 : 0;
    buf[3] = 0xA5; // marker that the memory holds a valid state
    i2c_write_blocking(EEPROM_I2C, EEPROM_ADDR, buf, 4, false);
    sleep_ms(10);
}

// Reads the saved state; falls back to zero if it is not valid
void read_eeprom_state(int *dispensed, bool *turning) {
    uint8_t reg = 0x00;
    uint8_t data[3] = {0};
    i2c_write_blocking(EEPROM_I2C, EEPROM_ADDR, &reg, 1, true);
    i2c_read_blocking(EEPROM_I2C, EEPROM_ADDR, data, 3, false);

    if (data[2] == 0xA5 && data[0] <= PILL_SLOTS) {
        *dispensed = data[0];
        *turning = (data[1] == 1);
    } else {
        *dispensed = 0;
        *turning = false;
    }
}

// --- Motor ---

// Moves the stepper motor one half-step
void step_motor(int *step_idx) {
    const uint8_t seq[8][4] = {
        {1, 0, 0, 0},
        {1, 1, 0, 0},
        {0, 1, 0, 0},
        {0, 1, 1, 0},
        {0, 0, 1, 0},
        {0, 0, 1, 1},
        {0, 0, 0, 1},
        {1, 0, 0, 1}
    };

    int idx = *step_idx;
    gpio_put(MOTOR_IN1, seq[idx][0]);
    gpio_put(MOTOR_IN2, seq[idx][1]);
    gpio_put(MOTOR_IN3, seq[idx][2]);
    gpio_put(MOTOR_IN4, seq[idx][3]);

    *step_idx = (idx + 1) % 8;
    sleep_ms(2);
}

// Turns off all motor coils
void stop_motor(void) {
    gpio_put(MOTOR_IN1, 0);
    gpio_put(MOTOR_IN2, 0);
    gpio_put(MOTOR_IN3, 0);
    gpio_put(MOTOR_IN4, 0);
}

// Calibrates the wheel position using the opto sensor
void calibrate_wheel(int *step_idx) {
    // at least one full turn, then stop at the calibration opening
    printf("calibrating wheel\n");
    for (int i = 0; i < STEPS_PER_REV; i++) {
        step_motor(step_idx);
    }
    while (gpio_get(OPTO_PIN) != 0) {
        step_motor(step_idx);
    }
    stop_motor();
}

// --- Dispensing ---

// Turns the wheel one compartment and checks with the piezo
// whether a pill dropped. Returns true if a pill was detected.
bool turn_one_slot_and_check_piezo(int *step_idx, int *dispensed) {
    int slot_steps = STEPS_PER_REV / COMPARTMENTS;
    bool detected = false;

    // makes sure "PILL DROPPED!" is printed only once
    bool pill_reported = false;
    // mark "turn in progress" in the EEPROM in case of power loss
    write_eeprom_state(*dispensed, true);

    // Serial monitoring
    printf("\nCompartment %d of %d\n", *dispensed + 1, PILL_SLOTS);
    printf("Motor rotating...\n");

    // Reset flag and enable interrupt
    start_piezo_detection();

    for (int i = 0; i < slot_steps; i++) {
        step_motor(step_idx);

        if (*pill_dropped_flag() && !pill_reported) {
            sensed_a_pill();
            pill_reported = true;
        }
    }

    stop_motor();

    printf("Motor stopped. Waiting for pill...\n");

    // give the pill time to fall ~3.5 cm to the sensor
    sleep_ms(300);

    stop_piezo_detection();
    detected = *pill_dropped_flag();

    if (detected && !pill_reported) {
        sensed_a_pill();
    }
    else if (!detected) {
        no_pill_detected();
    }

    // update the count and mark the turn as finished
    (*dispensed)++;
    write_eeprom_state(*dispensed, false);

    return detected;
}

#endif