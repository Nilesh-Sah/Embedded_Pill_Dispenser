#ifndef CONFIG_H
#define CONFIG_H

// Pins and settings (check the button pins on your own board)

// Stepper motor driver inputs
#define MOTOR_IN1 2
#define MOTOR_IN2 3
#define MOTOR_IN3 6
#define MOTOR_IN4 13

#define OPTO_PIN  28   // opto sensor: reads 0 when the opening is aligned
#define PIEZO_PIN 27   // piezo sensor: falling edge when a pill hits it

#define LED_PIN       20 // LEDs are on GP20-GP22
#define BTN_CAL_PIN   9  // calibration button -> check the correct GP pin
#define BTN_START_PIN 8  // start button -> check the correct GP pin

// LoRa module (UART)
#define LORA_UART uart1
#define LORA_TX_PIN 4
#define LORA_RX_PIN 5

// EEPROM (I2C)
#define EEPROM_I2C i2c0
#define EEPROM_SDA_PIN 16
#define EEPROM_SCL_PIN 17
#define EEPROM_ADDR 0x50 // check the EEPROM address if needed

// Dispenser settings
#define STEPS_PER_REV 4096 // check the motor's steps per revolution
#define COMPARTMENTS 8     // 7 for pills + 1 for calibration
#define PILL_SLOTS 7
#define STEP_DELAY_MS 7000 // delay between pills in ms (7 s for testing, 30 s in the spec)

#endif