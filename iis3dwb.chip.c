#include "wokwi-api.h"
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

#define AMOSTRAS 256
#define INTERVALO 0.0000375
#define PI2 6.283185307

pin_t cs;
spi_dev_t spi;

uint32_t intensidade;
uint32_t frequencia;

uint8_t comando;
uint8_t dados[AMOSTRAS * 6];

bool recebendoComando;

void gerarAmostras() {

  float amp = attr_read_float(intensidade);
  float freq = attr_read_float(frequencia);

  for (int i = 0; i < AMOSTRAS; i++) {

    float tempo = i * INTERVALO;
    float fase = PI2 * freq * tempo;

    float x = amp * sin(fase);
    float y = amp * 0.6 * cos(fase);
    float z = 1 + amp * 0.3 * sin(fase);

    int16_t valores[3] = {
      x * 16000,
      y * 16000,
      z * 16000
    };

    for (int eixo = 0; eixo < 3; eixo++) {

      int posicao = i * 6 + eixo * 2;

      dados[posicao] = valores[eixo] & 0xFF;
      dados[posicao + 1] = valores[eixo] >> 8;
    }
  }
}

void responder(void *usuario,
               uint8_t *buffer,
               uint32_t quantidade) {

  if (quantidade == 0) return;

  if (recebendoComando) {

    recebendoComando = false;

    if (buffer[0] == 0x8F) {

      dados[0] = 0x7B;

      spi_start(spi, dados, 1);

    } else if (buffer[0] == 0xF0) {

      gerarAmostras();

      spi_start(spi, dados, sizeof(dados));
    }
  }
}

void selecionar(void *usuario,
                pin_t pino,
                uint32_t valor) {

  if (valor == LOW) {

    recebendoComando = true;

    comando = 0;

    spi_start(spi, &comando, 1);

  } else {

    spi_stop(spi);
  }
}

void chip_init() {

  intensidade = attr_init_float("amplitude", 0.3);
  frequencia = attr_init_float("frequency", 100);

  cs = pin_init("CS", INPUT_PULLUP);

  pin_init("VCC", INPUT);
  pin_init("GND", INPUT);
  pin_init("INT1", OUTPUT_LOW);
  pin_init("INT2", OUTPUT_LOW);

  spi_config_t configuracao = {
    .sck = pin_init("SCK", INPUT),
    .mosi = pin_init("MOSI", INPUT),
    .miso = pin_init("MISO", INPUT),
    .mode = 0,
    .done = responder
  };

  spi = spi_init(&configuracao);

  pin_watch_config_t monitor = {
    .edge = BOTH,
    .pin_change = selecionar
  };

  pin_watch(cs, &monitor);
}