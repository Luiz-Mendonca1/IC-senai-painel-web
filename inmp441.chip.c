// =====================================================================
//  inmp441.chip.c
//  Microfone I2S INMP441 para o Wokwi. Gera ruído branco no nível
//  escolhido no slider e, se quiser, um tom por cima (zumbido do motor).
// =====================================================================
#include "wokwi-api.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#define SPL_FUNDO_DE_ESCALA  120.0f      // 0 dBFS = 120 dB SPL (sensibilidade de -26 dBFS a 94 dB SPL)
#define BITS_AMOSTRA         24
#define FUNDO_DE_ESCALA      8388607.0f  // maior valor de 24 bits com sinal
#define PARTE_DO_RUIDO       0.8f        // do total: 80% da potência é ruído, 20% é o tom
#define DOIS_PI              6.2831853f

typedef struct {
  pin_t sck, ws, sd, lr, vdd;
  uint32_t attr_spl, attr_freq;
  int ws_anterior;
  int minha_vez;      // a palavra atual é do meu canal?
  int bits_enviados;
  uint32_t palavra;
  float fase;         // posição do tom, de 0 a 1
  uint64_t ultimo_ns;
} chip_t;

// Ruído gaussiano com média 0 e desvio 1 (Box-Muller)
static float gaussiano(void) {
  double u1 = (rand() + 1.0) / ((double)RAND_MAX + 2.0);
  double u2 = rand() / ((double)RAND_MAX + 1.0);
  return sqrtf(-2.0f * logf((float)u1)) * cosf(DOIS_PI * (float)u2);
}

static uint32_t gerar_amostra(chip_t *chip) {
  float spl  = attr_read_float(chip->attr_spl);
  float freq = attr_read_float(chip->attr_freq);
  float nivel = powf(10.0f, (spl - SPL_FUNDO_DE_ESCALA) / 20.0f);

  // o tom avança conforme o tempo simulado entre uma amostra e outra
  uint64_t agora = get_sim_nanos();
  if (chip->ultimo_ns != 0) {
    chip->fase += freq * (agora - chip->ultimo_ns) * 1e-9f;
    chip->fase -= floorf(chip->fase);
  }
  chip->ultimo_ns = agora;

  // sem tom, toda a potência é ruído
  float parte_ruido = (freq > 0) ? PARTE_DO_RUIDO : 1.0f;
  float valor = sqrtf(parte_ruido) * gaussiano();
  if (freq > 0) valor += sqrtf(2.0f * (1.0f - parte_ruido)) * sinf(DOIS_PI * chip->fase);

  float amostra = valor * nivel * FUNDO_DE_ESCALA;
  if (amostra >  FUNDO_DE_ESCALA) amostra =  FUNDO_DE_ESCALA;
  if (amostra < -FUNDO_DE_ESCALA) amostra = -FUNDO_DE_ESCALA;
  return (uint32_t)(int32_t)amostra & 0xFFFFFF;
}

// O dado muda na descida do SCK. O primeiro bit sai um clock depois do WS mudar.
static void na_descida_do_sck(void *dados, pin_t pino, uint32_t valor) {
  chip_t *chip = (chip_t *)dados;
  int ws = pin_read(chip->ws);

  if (ws != chip->ws_anterior) {
    chip->ws_anterior = ws;
    chip->bits_enviados = 0;
    // LR no GND responde quando WS = 0, LR no VDD responde quando WS = 1
    chip->minha_vez = pin_read(chip->vdd) && (ws == pin_read(chip->lr));
    pin_mode(chip->sd, INPUT);
    if (chip->minha_vez) chip->palavra = gerar_amostra(chip);
    return;
  }

  if (!chip->minha_vez) return;

  if (chip->bits_enviados < BITS_AMOSTRA) {
    pin_mode(chip->sd, OUTPUT);
    pin_write(chip->sd, (chip->palavra >> (BITS_AMOSTRA - 1 - chip->bits_enviados)) & 1);
    chip->bits_enviados++;
  } else {
    pin_mode(chip->sd, INPUT);   // depois do último bit o SD fica solto
    chip->minha_vez = 0;
  }
}

void chip_init(void) {
  chip_t *chip = malloc(sizeof(chip_t));
  chip->sck = pin_init("SCK", INPUT);
  chip->ws  = pin_init("WS", INPUT);
  chip->sd  = pin_init("SD", INPUT);
  chip->lr  = pin_init("LR", INPUT_PULLDOWN);   // sem ligação = canal esquerdo
  chip->vdd = pin_init("VDD", INPUT);
  pin_init("GND", INPUT);

  chip->attr_spl  = attr_init_float("spl", 60.0f);
  chip->attr_freq = attr_init_float("freq", 0.0f);

  chip->ws_anterior = -1;
  chip->minha_vez = 0;
  chip->bits_enviados = 0;
  chip->palavra = 0;
  chip->fase = 0;
  chip->ultimo_ns = 0;

  pin_watch_config_t config = {
    .edge = FALLING,
    .pin_change = na_descida_do_sck,
    .user_data = chip,
  };
  pin_watch(chip->sck, &config);
}
