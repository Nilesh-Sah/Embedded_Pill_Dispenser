#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "config.h"
#include "dispenser.h"
#include "lora.h"

int main(void) {
    init_hw();

    // local variables in main
    int pills_dispensed = 0;
    int step_idx = 0;
    bool was_turning = false;
    const char *appkey = "3757719bc86a317435d0595f074119da";

    // join LoRa, load the saved state and report boot
    bool lora_joined = join_lora(appkey);
    read_eeprom_state(&pills_dispensed, &was_turning);
    send_lora_status(lora_joined, "boot");

    // if power was lost during a turn, recalibrate and move back to the current position
    if (was_turning) {
        send_lora_status(lora_joined, "power loss during turn");
        calibrate_wheel(&step_idx);
        int slot_steps = STEPS_PER_REV / COMPARTMENTS;
        for (int i = 0; i < pills_dispensed * slot_steps; i++) {
            step_motor(&step_idx);
        }
        stop_motor();
        write_eeprom_state(pills_dispensed, false);
    }

    while (true) {
        if (pills_dispensed == 0) {
            // blink the LED and wait for the calibration button
            while (gpio_get(BTN_CAL_PIN) != 0) {
                blink_led(1, 250);
            }
            sleep_ms(200);

            calibrate_wheel(&step_idx);
            write_eeprom_state(0, false);

            // keep the LED on until the start button is pressed
            gpio_put(LED_PIN, 1);
            while (gpio_get(BTN_START_PIN) != 0) {
                sleep_ms(20);
            }
            gpio_put(LED_PIN, 0);
            sleep_ms(200);
        }

        // dispense pills one by one until all 7 are done
        while (pills_dispensed < PILL_SLOTS) {
            bool pill_ok = turn_one_slot_and_check_piezo(&step_idx, &pills_dispensed);

            if (pill_ok) {
                send_lora_status(lora_joined, "pill dispensed");
            } else {
                blink_led(5, 200);
                send_lora_status(lora_joined, "no pill detected");
            }

            if (pills_dispensed < PILL_SLOTS) {
                sleep_ms(STEP_DELAY_MS);
            }
        }

        // all 7 pills dispensed -> start over
        send_lora_status(lora_joined, "dispenser empty");
        pills_dispensed = 0;
        write_eeprom_state(0, false);
    }

    return 0;
}