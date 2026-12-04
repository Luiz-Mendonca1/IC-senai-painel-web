#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <math.h>

namespace Pins {
constexpr uint8_t VibrationCs = 5;
constexpr uint8_t MicSck = 16;
constexpr uint8_t MicWs = 17;
constexpr uint8_t MicSd = 34;
constexpr uint8_t CurrentAdc = 32;
constexpr uint8_t TemperatureData = 4;
constexpr uint8_t LedNormal = 25;
constexpr uint8_t LedWarning = 26;
constexpr uint8_t LedCritical = 27;
constexpr uint8_t Buzzer = 33;
}

constexpr uint16_t VibrationSamples = 256;
constexpr uint8_t MicSamples = 64;
constexpr uint32_t CurrentSamplePeriodUs = 1000;
constexpr uint32_t ReportPeriodMs = 1000;
constexpr uint32_t FirebasePutPeriodMs = 5000;
constexpr uint32_t WifiReconnectPeriodMs = 10000;
constexpr uint16_t AdcMaximum = 4095;
constexpr float AdcReferenceVolts = 3.3f;
constexpr float CurrentSensorPeakVolts = 1.4f;
constexpr float CurrentSensorMaximumAmps = 30.0f;
constexpr float TwoPi = 6.28318530718f;
constexpr char WifiSsid[] = "Wokwi-GUEST";
constexpr char WifiPassword[] = "";
constexpr char FirebaseUrl[] =
    "https://ic-senai-saude-maquinas-default-rtdb.firebaseio.com/monitoramento.json";

enum class Severity : uint8_t {
  Normal,
  Warning,
  Critical
};

struct SensorReading {
  float vibrationRms = 0;
  float vibrationFrequency = 0;
  float currentRms = 0;
  float soundDb = 0;
  float temperatureC = NAN;
  bool temperatureValid = false;
};

struct TrendTracker {
  float baseline = 0;
  uint8_t consecutiveIncreases = 0;
  bool initialized = false;
};

Adafruit_SSD1306 display(128, 64, &Wire, -1);
OneWire oneWire(Pins::TemperatureData);
DallasTemperature temperatureSensor(&oneWire);

uint8_t vibrationData[VibrationSamples * 6];
SensorReading reading;
TrendTracker vibrationTrend;
TrendTracker currentTrend;
TrendTracker soundTrend;
TrendTracker temperatureTrend;
uint32_t lastCurrentSampleUs = 0;
uint32_t lastReportMs = 0;
uint32_t lastTemperatureRequestMs = 0;
uint32_t lastFirebasePutMs = 0;
uint32_t lastWifiReconnectMs = 0;
uint16_t currentSampleCount = 0;
uint16_t currentAdcMinimum = AdcMaximum;
uint16_t currentAdcMaximum = 0;
float vibrationX = 0;
float vibrationY = 0;
float vibrationZ = 0;
Severity latestSystemStatus = Severity::Normal;
uint8_t latestRiskScore = 0;
bool latestTrendWarning = false;
bool wifiWasConnected = false;

void maintainWifi(uint32_t nowMs) {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiWasConnected) {
      Serial.print("# Wi-Fi conectado; IP=");
      Serial.println(WiFi.localIP());
      wifiWasConnected = true;
    }
    return;
  }

  wifiWasConnected = false;
  if (nowMs - lastWifiReconnectMs < WifiReconnectPeriodMs) return;

  lastWifiReconnectMs = nowMs;
  Serial.println("# Wi-Fi sem conexao; tentando reconectar...");
  WiFi.reconnect();
}

void readVibrationSensor() {
  SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
  digitalWrite(Pins::VibrationCs, LOW);
  SPI.transfer(0xF0);

  for (size_t i = 0; i < sizeof(vibrationData); ++i) {
    vibrationData[i] = SPI.transfer(0);
  }

  digitalWrite(Pins::VibrationCs, HIGH);
  SPI.endTransaction();
}

float vibrationAxisValue(uint16_t position) {
  const uint16_t raw = static_cast<uint16_t>(vibrationData[position]) |
                       (static_cast<uint16_t>(vibrationData[position + 1]) << 8);
  return static_cast<int16_t>(raw) / 16000.0f;
}

void calculateVibration() {
  float sumSquares = 0;
  float phaseSum = 0;
  float previousPhase = 0;

  for (uint16_t i = 0; i < VibrationSamples; ++i) {
    const uint16_t offset = i * 6;
    vibrationX = vibrationAxisValue(offset);
    vibrationY = vibrationAxisValue(offset + 2);
    vibrationZ = vibrationAxisValue(offset + 4);

    const float zWithoutGravity = vibrationZ - 1.0f;
    sumSquares += vibrationX * vibrationX +
                  vibrationY * vibrationY +
                  zWithoutGravity * zWithoutGravity;

    const float phase = atan2f(vibrationX, vibrationY / 0.6f);
    if (i > 0) {
      float difference = phase - previousPhase;
      if (difference > PI) difference -= TwoPi;
      if (difference < -PI) difference += TwoPi;
      phaseSum += difference;
    }
    previousPhase = phase;
  }

  reading.vibrationRms = sqrtf(sumSquares / VibrationSamples);
  reading.vibrationFrequency =
      fabsf(phaseSum / (VibrationSamples - 1)) / (TwoPi * 0.0000375f);
  if (reading.vibrationRms < 0.02f) {
    reading.vibrationFrequency = 0;
  }
}

float readMicrophoneSample() {
  uint32_t word = 0;
  for (uint8_t clock = 0; clock < 64; ++clock) {
    digitalWrite(Pins::MicWs, clock >= 32 ? HIGH : LOW);
    digitalWrite(Pins::MicSck, LOW);
    digitalWrite(Pins::MicSck, HIGH);
    if (clock >= 1 && clock <= 24) {
      word = (word << 1) | digitalRead(Pins::MicSd);
    }
  }

  const int32_t signedWord = static_cast<int32_t>(word << 8) >> 8;
  return signedWord / 8388608.0f;
}

void calculateSoundLevel() {
  float sumSquares = 0;
  for (uint8_t i = 0; i < MicSamples; ++i) {
    const float sample = readMicrophoneSample();
    sumSquares += sample * sample;
  }

  const float rms = sqrtf(sumSquares / MicSamples);
  reading.soundDb = 20.0f * log10f(rms + 1e-9f) + 120.0f;
}

void sampleCurrent() {
  const uint16_t adc = analogRead(Pins::CurrentAdc);
  if (adc < currentAdcMinimum) currentAdcMinimum = adc;
  if (adc > currentAdcMaximum) currentAdcMaximum = adc;
  ++currentSampleCount;
}

void calculateCurrent() {
  if (currentSampleCount == 0) {
    reading.currentRms = 0;
  } else {
    const float adcPeak = (currentAdcMaximum - currentAdcMinimum) / 2.0f;
    const float voltagePeak = adcPeak * AdcReferenceVolts / AdcMaximum;
    reading.currentRms =
        voltagePeak / CurrentSensorPeakVolts * CurrentSensorMaximumAmps;
    if (reading.currentRms < 0.2f) reading.currentRms = 0;
  }

  currentAdcMinimum = AdcMaximum;
  currentAdcMaximum = 0;
  currentSampleCount = 0;
}

void updateTemperature(uint32_t nowMs) {
  if (nowMs - lastTemperatureRequestMs < ReportPeriodMs) return;

  const float temperature = temperatureSensor.getTempCByIndex(0);
  reading.temperatureValid =
      temperature != DEVICE_DISCONNECTED_C && !isnan(temperature);
  reading.temperatureC = reading.temperatureValid ? temperature : NAN;

  temperatureSensor.requestTemperatures();
  lastTemperatureRequestMs = nowMs;
}

Severity vibrationSeverity() {
  if (reading.vibrationRms >= 0.8f) return Severity::Critical;
  if (reading.vibrationRms >= 0.4f) return Severity::Warning;
  return Severity::Normal;
}

Severity currentSeverity() {
  if (reading.currentRms > 12.0f) return Severity::Critical;
  if (reading.currentRms > 6.0f) return Severity::Warning;
  return Severity::Normal;
}

Severity soundSeverity() {
  if (reading.soundDb >= 100.0f) return Severity::Critical;
  if (reading.soundDb >= 85.0f) return Severity::Warning;
  return Severity::Normal;
}

Severity temperatureSeverity() {
  if (!reading.temperatureValid) return Severity::Normal;
  if (reading.temperatureC >= 85.0f) return Severity::Critical;
  if (reading.temperatureC >= 70.0f) return Severity::Warning;
  return Severity::Normal;
}

bool checkRisingTrend(TrendTracker &tracker, float value, float increaseLimit) {
  if (!tracker.initialized) {
    tracker.baseline = value;
    tracker.initialized = true;
    return false;
  }

  if (value > tracker.baseline + increaseLimit) {
    if (tracker.consecutiveIncreases < 3) {
      ++tracker.consecutiveIncreases;
    }
  } else {
    tracker.consecutiveIncreases = 0;
    // Keep upward drift from moving the reference before it becomes detectable.
    if (value < tracker.baseline) {
      tracker.baseline = tracker.baseline * 0.9f + value * 0.1f;
    }
  }
  return tracker.consecutiveIncreases >= 3;
}

bool detectRisingTrend() {
  bool rising = checkRisingTrend(vibrationTrend, reading.vibrationRms, 0.1f);
  rising |= checkRisingTrend(currentTrend, reading.currentRms, 1.0f);
  rising |= checkRisingTrend(soundTrend, reading.soundDb, 5.0f);
  if (reading.temperatureValid) {
    rising |= checkRisingTrend(temperatureTrend, reading.temperatureC, 5.0f);
  }
  return rising;
}

Severity systemSeverity(bool trendWarning) {
  Severity result = vibrationSeverity();
  const Severity severities[] = {
      currentSeverity(), soundSeverity(), temperatureSeverity()};
  for (Severity severity : severities) {
    if (static_cast<uint8_t>(severity) > static_cast<uint8_t>(result)) {
      result = severity;
    }
  }
  if (result == Severity::Normal && trendWarning) {
    result = Severity::Warning;
  }
  return result;
}

const char *severityName(Severity severity) {
  switch (severity) {
    case Severity::Warning: return "ALERTA";
    case Severity::Critical: return "CRITICO";
    default: return "NORMAL";
  }
}

uint8_t severityPoints(Severity severity, uint8_t maximumPoints) {
  if (severity == Severity::Critical) return maximumPoints;
  if (severity == Severity::Warning) return maximumPoints / 2;
  return 0;
}

uint8_t calculateRiskScore(bool trendWarning) {
  uint16_t score = severityPoints(vibrationSeverity(), 30) +
                   severityPoints(currentSeverity(), 25) +
                   severityPoints(soundSeverity(), 20) +
                   severityPoints(temperatureSeverity(), 25);
  if (trendWarning) score += 10;
  return score > 100 ? 100 : score;
}

void updateIndicators(Severity status) {
  digitalWrite(Pins::LedNormal, status == Severity::Normal);
  digitalWrite(Pins::LedWarning, status == Severity::Warning);
  digitalWrite(Pins::LedCritical, status == Severity::Critical);

  if (status == Severity::Critical) {
    tone(Pins::Buzzer, 1800, 200);
  } else {
    noTone(Pins::Buzzer);
  }
}

void updateDisplay(Severity status, uint8_t riskScore, bool trendWarning) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("MONITOR DE MAQUINAS");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 14);
  display.print("Estado: ");
  display.println(severityName(status));
  display.setCursor(0, 24);
  display.print("Vib:");
  display.print(reading.vibrationRms, 2);
  display.print("g I:");
  display.print(reading.currentRms, 1);
  display.println("A");
  display.setCursor(0, 34);
  display.print("Som:");
  display.print(reading.soundDb, 0);
  display.print("dB T:");
  if (reading.temperatureValid) {
    display.print(reading.temperatureC, 1);
    display.println("C");
  } else {
    display.println("--");
  }
  display.setCursor(0, 44);
  display.print("Tendencia: ");
  display.println(trendWarning ? "SUBINDO" : "ESTAVEL");
  display.setCursor(0, 54);
  display.print("Indice de risco: ");
  display.print(riskScore);
  display.println("%");
  display.display();
}

void printTelemetry(Severity status, uint8_t riskScore, bool trendWarning,
                    uint32_t nowMs) {
  Serial.print(nowMs);
  Serial.print(',');
  Serial.print(reading.vibrationRms, 4);
  Serial.print(',');
  Serial.print(reading.vibrationFrequency, 1);
  Serial.print(',');
  Serial.print(reading.currentRms, 2);
  Serial.print(',');
  Serial.print(reading.soundDb, 1);
  Serial.print(',');
  if (reading.temperatureValid) Serial.print(reading.temperatureC, 2);
  else Serial.print("nan");
  Serial.print(',');
  Serial.print(severityName(vibrationSeverity()));
  Serial.print(',');
  Serial.print(severityName(currentSeverity()));
  Serial.print(',');
  Serial.print(severityName(soundSeverity()));
  Serial.print(',');
  Serial.print(reading.temperatureValid
                   ? severityName(temperatureSeverity())
                   : "SEM_LEITURA");
  Serial.print(',');
  Serial.print(severityName(status));
  Serial.print(',');
  Serial.print(riskScore);
  Serial.print(',');
  Serial.println(trendWarning ? "SUBINDO" : "ESTAVEL");
}

void sendFirebaseTelemetry(Severity status, uint8_t riskScore,
                           bool trendWarning) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("# Wi-Fi desconectado; status=");
    Serial.print(static_cast<int>(WiFi.status()));
    if (WiFi.status() == WL_IDLE_STATUS) {
      Serial.println(" (conexao ainda em andamento)");
    } else {
      Serial.println();
    }
    return;
  }

  char temperatureJson[16];
  if (reading.temperatureValid) {
    snprintf(temperatureJson, sizeof(temperatureJson), "%.2f",
             reading.temperatureC);
  } else {
    snprintf(temperatureJson, sizeof(temperatureJson), "null");
  }

  char payload[384];
  snprintf(payload, sizeof(payload),
           "{\"corrente\":%.2f,"
           "\"vibracao\":{\"rms_g\":%.4f,\"frequencia_hz\":%.1f},"
           "\"som_db\":%.1f,\"temperatura_c\":%s,"
           "\"estados\":{\"corrente\":\"%s\",\"vibracao\":\"%s\","
           "\"som\":\"%s\",\"temperatura\":\"%s\"},"
           "\"status\":\"%s\",\"indice_risco\":%u,\"tendencia\":\"%s\"}",
           reading.currentRms, reading.vibrationRms,
           reading.vibrationFrequency, reading.soundDb, temperatureJson,
           severityName(currentSeverity()), severityName(vibrationSeverity()),
           severityName(soundSeverity()),
           reading.temperatureValid ? severityName(temperatureSeverity())
                                    : "SEM_LEITURA",
           severityName(status), static_cast<unsigned int>(riskScore),
           trendWarning ? "SUBINDO" : "ESTAVEL");

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  if (!http.begin(client, FirebaseUrl)) {
    Serial.println("# ERRO: nao foi possivel iniciar conexao com Firebase");
    return;
  }

  http.addHeader("Content-Type", "application/json");
  const int responseCode = http.PUT(payload);
  if (responseCode > 0) {
    Serial.print("# Firebase HTTP ");
    Serial.println(responseCode);
    Serial.print("# Firebase resposta: ");
    Serial.println(http.getString());
  } else {
    Serial.print("# ERRO: envio ao Firebase falhou: ");
    Serial.println(http.errorToString(responseCode));
  }
  http.end();
}

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WifiSsid, WifiPassword, 6);
  lastWifiReconnectMs = millis();
  Serial.println("# Conectando ao Wi-Fi Wokwi-GUEST");

  pinMode(Pins::VibrationCs, OUTPUT);
  digitalWrite(Pins::VibrationCs, HIGH);
  SPI.begin(18, 19, 23, Pins::VibrationCs);

  pinMode(Pins::MicSck, OUTPUT);
  pinMode(Pins::MicWs, OUTPUT);
  pinMode(Pins::MicSd, INPUT);
  digitalWrite(Pins::MicSck, HIGH);
  digitalWrite(Pins::MicWs, HIGH);

  pinMode(Pins::LedNormal, OUTPUT);
  pinMode(Pins::LedWarning, OUTPUT);
  pinMode(Pins::LedCritical, OUTPUT);
  pinMode(Pins::Buzzer, OUTPUT);

  analogReadResolution(12);
  analogSetPinAttenuation(Pins::CurrentAdc, ADC_11db);

  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("# ERRO: OLED SSD1306 nao inicializado");
  }

  temperatureSensor.begin();
  temperatureSensor.setWaitForConversion(false);
  temperatureSensor.requestTemperatures();
  lastTemperatureRequestMs = millis();

  lastCurrentSampleUs = micros();
  lastReportMs = millis();
  lastFirebasePutMs = millis();
  Serial.println("uptime_ms,vibration_rms_g,vibration_hz,current_rms_a,sound_db_spl,temperature_c,vibration_state,current_state,sound_state,temperature_state,system_state,risk_score,trend_state");
}

void loop() {
  const uint32_t nowUs = micros();
  if (nowUs - lastCurrentSampleUs >= CurrentSamplePeriodUs) {
    // Sample twice per simulator output tick to avoid missing the waveform peaks.
    lastCurrentSampleUs += CurrentSamplePeriodUs;
    sampleCurrent();
  }

  const uint32_t nowMs = millis();
  maintainWifi(nowMs);

  if (nowMs - lastReportMs >= ReportPeriodMs) {
    lastReportMs = nowMs;

    readVibrationSensor();
    calculateVibration();
    calculateCurrent();
    calculateSoundLevel();
    updateTemperature(nowMs);

    const bool trendWarning = detectRisingTrend();
    const Severity status = systemSeverity(trendWarning);
    latestSystemStatus = status;
    const uint8_t riskScore = calculateRiskScore(trendWarning);
    latestRiskScore = riskScore;
    latestTrendWarning = trendWarning;
    updateIndicators(status);
    updateDisplay(status, riskScore, trendWarning);
    printTelemetry(status, riskScore, trendWarning, nowMs);
  }

  if (nowMs - lastFirebasePutMs >= FirebasePutPeriodMs) {
    lastFirebasePutMs = nowMs;
    sendFirebaseTelemetry(latestSystemStatus, latestRiskScore,
                          latestTrendWarning);
  }
}
