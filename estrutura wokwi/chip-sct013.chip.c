// Wokwi Custom Chip - Emulador SCT-013
// SPDX-License-Identifier: MIT
#include "wokwi-api.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
  pin_t pin_out;
  pin_t pin_gnd;
  uint32_t attr_current;
  double phase;
  uint32_t tick_count;
  uint32_t last_logged_irrms;
} chip_state_t;

static void on_timer_tick(void *user_data) {
  chip_state_t *chip = (chip_state_t*)user_data;
  if (!chip) return;

  uint32_t i_rms = attr_read(chip->attr_current);

  // Mapeia 0 a 30 A para uma amplitude de pico de 0 a 1.4V
  double v_peak = ((double)i_rms / 30.0) * 1.4;

  // Avança a fase da onda senoidal de 60 Hz (2 * PI * 60 * 0.002s)
  chip->phase += 0.753982236;
  if (chip->phase >= 2.0 * M_PI) {
    chip->phase -= 2.0 * M_PI;
  }

  // Tensão com offset DC de 1.65V (sinal oscila entre 0.25V e 3.05V)
  float voltage = 1.65f + (float)(v_peak * sin(chip->phase));
  if (voltage < 0.0f) voltage = 0.0f;
  if (voltage > 3.3f) voltage = 3.3f;

  pin_dac_write(chip->pin_out, voltage);

  chip->tick_count++;

  // Log contínuo a cada 500 ticks (500 * 2000 us = 1 segundo) ou quando o slider muda
  if ((chip->tick_count % 500 == 0) || (i_rms != chip->last_logged_irrms)) {
    const char *estado_chip = "NORMAL";
    if (i_rms > 12) {
      estado_chip = "CRITICO";
    } else if (i_rms > 6) {
      estado_chip = "ALERTA";
    }

    printf("[Chip SCT-013 | Tick %u] I_RMS: %u A | Estado: %s | V_OUT: %.3f V | Fase: %.2f rad\n",
           chip->tick_count,
           i_rms,
           estado_chip,
           voltage,
           chip->phase);

    chip->last_logged_irrms = i_rms;
  }
}

void chip_init() {
  chip_state_t *chip = (chip_state_t*)malloc(sizeof(chip_state_t));
  if (!chip) return;

  chip->pin_gnd = pin_init("GND", INPUT_PULLDOWN);
  chip->pin_out = pin_init("OUT", ANALOG);
  chip->attr_current = attr_init("I_RMS", 5);
  chip->phase = 0.0;
  chip->tick_count = 0;
  chip->last_logged_irrms = 5;

  static timer_config_t timer_config;
  timer_config.callback = on_timer_tick;
  timer_config.user_data = chip;

  timer_t timer = timer_init(&timer_config);
  timer_start(timer, 2000, true);

  printf("[Custom Chip SCT-013] Inicializado com Sucesso! (I_RMS inicial: 5 A)\n");
}