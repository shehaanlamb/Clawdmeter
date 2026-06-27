#include "../../hal/touch_hal.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>
#include <TouchDrvCSTXXX.hpp>

static TouchDrvCST92xx touch;

// While a press is latched, re-poll the controller at least this often even
// without a fresh interrupt, so a missed lift-edge INT (EMI, a dropped edge, an
// I2C NACK — all more likely the longer the device runs) can't leave
// touch_pressed stuck true forever, which would freeze LVGL on a phantom held
// finger and stop all taps until reboot. The idle (not-pressed) path stays
// purely interrupt-driven — no I2C traffic when nothing is touching.
static const uint32_t TOUCH_RELEASE_POLL_MS = 60;

static volatile bool     touch_data_ready = false;
static volatile bool     touch_pressed = false;
static volatile uint16_t touch_x = 0;
static volatile uint16_t touch_y = 0;

static void IRAM_ATTR touch_isr(void) {
    touch_data_ready = true;
}

void touch_hal_init(void) {
    touch.setPins(TP_RST, TP_INT);
    if (!touch.begin(Wire, CST9220_ADDR, IIC_SDA, IIC_SCL)) {
        Serial.println("Touch init failed");
        return;
    }
    touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
    touch.setSwapXY(true);
    touch.setMirrorXY(true, false);
    pinMode(TP_INT, INPUT_PULLUP);
    attachInterrupt(TP_INT, touch_isr, FALLING);
    Serial.println("Touch init OK");
}

void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) {
    static uint32_t last_poll_ms = 0;
    uint32_t now = millis();
    // Re-read on a fresh interrupt, OR — while a press is still latched — on a
    // throttled fallback poll, so a missed lift-edge interrupt can't latch
    // "pressed" forever. Bounds a stuck press to TOUCH_RELEASE_POLL_MS.
    bool do_read = touch_data_ready ||
        (touch_pressed && (uint32_t)(now - last_poll_ms) >= TOUCH_RELEASE_POLL_MS);
    if (do_read) {
        touch_data_ready = false;
        last_poll_ms = now;
        int16_t tx[5], ty[5];
        uint8_t n = touch.getPoint(tx, ty, touch.getSupportTouchPoint());
        if (n > 0) {
            touch_pressed = true;
            touch_x = (uint16_t)tx[0];
            touch_y = (uint16_t)ty[0];
        } else {
            touch_pressed = false;
        }
    }
    *x = touch_x;
    *y = touch_y;
    *pressed = touch_pressed;
}
