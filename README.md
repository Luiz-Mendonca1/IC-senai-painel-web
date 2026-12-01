# Dashboard Firebase

Página estática em HTML, CSS e JavaScript que consulta o caminho
`/monitoramento.json` do Realtime Database a cada cinco segundos. Mostra
corrente, vibração, ruído, temperatura, estados individuais, risco e tendência.

## Executar

Abra um terminal nesta pasta e inicie um servidor local:

```powershell
py -m http.server 8000
```

Depois, acesse <http://localhost:8000>.

O Firebase precisa permitir leitura pública neste caminho. Se a página mostrar
erro de permissão, revise as regras de leitura do Realtime Database. O firmware
grava apenas a leitura mais recente em `/monitoramento.json`.


# Monitoramento integrado de máquinas (Wokwi)

Projeto ESP32 que reúne os sensores de vibração IIS3DWB, corrente SCT-013 e
ruído INMP441, além do sensor de temperatura DS18B20. Abra esta pasta como um
projeto Wokwi; os modelos dos sensores simulados e as bibliotecas Arduino estão
incluídos.

## Leituras e pinos

| Sensor/periférico | Conexão ESP32 |
| --- | --- |
| IIS3DWB (SPI) | CS 5, SCK 18, MISO 19, MOSI 23 |
| INMP441 | SCK 16, WS 17, SD 34 |
| SCT-013 simulado | OUT 32 (ADC) |
| DS18B20 | DQ 4, com pull-up de 4,7 kΩ para 3V3 |
| OLED SSD1306 (I2C) | SDA 21, SCL 22 |
| LEDs verde/amarelo/vermelho | 25 / 26 / 27 |
| Buzzer | 33 |

O monitor serial publica uma linha CSV por segundo com as leituras, estados por
sensor, estado geral, índice de risco e tendência. O índice combina os níveis
de vibração, corrente, ruído e temperatura. Uma tendência crescente persistente
(três leituras seguidas acima da linha de base por sensor) gera um alerta
antecipado; os limites atuais são pontos de partida e devem ser calibrados
para cada máquina e condição operacional.

O ESP32 conecta-se à rede `Wokwi-GUEST` e envia, a cada cinco segundos, as
leituras de corrente, vibração, ruído e temperatura, os estados individuais,
risco e tendência em JSON por HTTPS via `PUT` para `/monitoramento.json` no
Realtime Database do Firebase. As regras do banco precisam permitir essa
gravação.

O dashboard web está na pasta `dashboard-firebase`; consulte o README dessa
pasta para executá-lo localmente.

Limites iniciais do firmware: vibração em 0,4/0,8 g, corrente acima de 6/12 A,
ruído em 85/100 dB SPL e temperatura em 70/85 °C (alerta/crítico).

Este firmware faz detecção heurística de limites e tendências, não previsão de
vida útil nem diagnóstico por aprendizado de máquina. O CSV pode ser usado para
análise histórica ou treinamento de um modelo externo. Os valores do IIS3DWB,
SCT-013 e INMP441 são gerados por modelos customizados do Wokwi; este projeto
não deve ser instalado em máquinas reais sem substituir/validar os drivers,
calibrar os limites e testar o condicionamento e isolamento elétricos dos
sensores, especialmente o circuito de corrente, antes de conectá-los ao ESP32.
