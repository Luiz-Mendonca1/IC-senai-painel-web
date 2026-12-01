const FIREBASE_URL =
  "https://ic-senai-saude-maquinas-default-rtdb.firebaseio.com/monitoramento.json";
const POLL_INTERVAL_MS = 5000;
const MAX_CURRENT_AMPS = 30;

const connection = document.querySelector("#connection");
const connectionLabel = document.querySelector("#connection-label");
const currentValue = document.querySelector("#current-value");
const needle = document.querySelector("#needle");
const currentSensorStatus = document.querySelector("#current-sensor-status");
const statusValue = document.querySelector("#status-value");
const riskValue = document.querySelector("#risk-value");
const trendValue = document.querySelector("#trend-value");
const vibrationValue = document.querySelector("#vibration-value");
const vibrationFrequency = document.querySelector("#vibration-frequency");
const vibrationStatus = document.querySelector("#vibration-status");
const soundValue = document.querySelector("#sound-value");
const soundStatus = document.querySelector("#sound-status");
const temperatureValue = document.querySelector("#temperature-value");
const temperatureStatus = document.querySelector("#temperature-status");
const updatedAt = document.querySelector("#updated-at");
const errorMessage = document.querySelector("#error-message");

function setConnection(state, label) {
  connection.classList.remove("is-loading", "is-online", "is-offline", "is-error");
  connection.classList.add(`is-${state}`);
  connectionLabel.textContent = label;
}

function normalizeStatus(status) {
  const normalized = String(status).trim().toUpperCase();
  if (normalized === "NORMAL") return "NORMAL";
  if (normalized === "ALERTA" || normalized === "WARNING") return "ALERTA";
  if (normalized === "CRITICO" || normalized === "CRÍTICO" || normalized === "CRITICAL") {
    return "CRITICO";
  }
  throw new Error(`Estado recebido do Firebase não reconhecido: ${normalized || "(vazio)"}`);
}

function normalizeSensorStatus(status) {
  if (String(status).trim().toUpperCase() === "SEM_LEITURA") return "SEM_LEITURA";
  return normalizeStatus(status);
}

function readNumber(value, field) {
  const number = Number(value);
  if (!Number.isFinite(number)) {
    throw new Error(`O campo "${field}" não contém um número válido.`);
  }
  return number;
}

function updateSensorState(element, status) {
  const labels = {
    NORMAL: "NORMAL",
    ALERTA: "ALERTA",
    CRITICO: "CRÍTICO",
    SEM_LEITURA: "SEM LEITURA",
  };
  element.textContent = labels[status];
  element.classList.remove("is-normal", "is-warning", "is-critical", "is-missing");
  const stateClasses = {
    NORMAL: "is-normal",
    ALERTA: "is-warning",
    CRITICO: "is-critical",
    SEM_LEITURA: "is-missing",
  };
  element.classList.add(stateClasses[status]);
}

function updateGauge(amps) {
  const clampedAmps = Math.min(Math.max(amps, 0), MAX_CURRENT_AMPS);
  const rotation = -90 + (clampedAmps / MAX_CURRENT_AMPS) * 180;
  needle.setAttribute("transform", `rotate(${rotation} 120 120)`);
  needle.classList.toggle("is-warning", amps > 6 && amps <= 12);
  needle.classList.toggle("is-critical", amps > 12);
  currentValue.textContent = amps.toFixed(1);
}

function updateSensorReadings(data) {
  updateSensorState(currentSensorStatus, data.sensorStatuses.corrente);
  vibrationValue.textContent = data.vibrationRms.toFixed(4);
  vibrationFrequency.textContent = `${data.vibrationFrequency.toFixed(1)} Hz`;
  updateSensorState(vibrationStatus, data.sensorStatuses.vibracao);
  soundValue.textContent = data.soundDb.toFixed(1);
  updateSensorState(soundStatus, data.sensorStatuses.som);
  temperatureValue.textContent = data.temperatureC === null
    ? "--.-"
    : data.temperatureC.toFixed(1);
  updateSensorState(temperatureStatus, data.sensorStatuses.temperatura);
  riskValue.textContent = `${data.riskScore}%`;
  trendValue.textContent = data.trend === "SUBINDO" ? "SUBINDO" : "ESTÁVEL";
}

function updateStatus(status) {
  const lightIds = {
    NORMAL: "light-normal",
    ALERTA: "light-warning",
    CRITICO: "light-critical",
  };
  const labels = {
    NORMAL: "NORMAL",
    ALERTA: "ALERTA",
    CRITICO: "CRÍTICO",
  };
  const activeLightId = lightIds[status];

  document.querySelectorAll(".light").forEach((light) => {
    const active = light.id === activeLightId;
    light.classList.toggle("is-on", active);
    light.setAttribute("aria-current", active ? "true" : "false");
  });

  statusValue.textContent = labels[status];
  statusValue.classList.toggle("is-warning", status === "ALERTA");
  statusValue.classList.toggle("is-critical", status === "CRITICO");
}

async function refreshData() {
  setConnection("loading", "Atualizando...");
  errorMessage.hidden = true;
  let connectionState = "offline";
  let connectionStatusLabel = "Sem conexão";

  try {
    const response = await fetch(FIREBASE_URL, { cache: "no-store" });
    if (!response.ok) {
      connectionState = "error";
      connectionStatusLabel = `HTTP ${response.status}`;
      throw new Error(`Firebase respondeu HTTP ${response.status}`);
    }
    connectionState = "online";
    connectionStatusLabel = "Conectado";

    const data = await response.json();
    if (!data || typeof data !== "object") {
      throw new Error("Ainda não há uma leitura disponível no Firebase.");
    }

    if (!data.vibracao || typeof data.vibracao !== "object" || !data.estados) {
      throw new Error("Atualize o firmware para enviar os dados de todos os sensores.");
    }

    const amps = readNumber(data.corrente, "corrente");
    const vibrationRms = readNumber(data.vibracao.rms_g, "vibracao.rms_g");
    const vibrationFrequency = readNumber(
      data.vibracao.frequencia_hz,
      "vibracao.frequencia_hz",
    );
    const soundDb = readNumber(data.som_db, "som_db");
    const temperatureC = data.temperatura_c === null
      ? null
      : readNumber(data.temperatura_c, "temperatura_c");
    const riskScore = readNumber(data.indice_risco, "indice_risco");
    const status = normalizeStatus(data.status);
    const trend = String(data.tendencia).trim().toUpperCase();
    if (trend !== "SUBINDO" && trend !== "ESTAVEL") {
      throw new Error(`Tendência recebida do Firebase não reconhecida: ${trend}`);
    }
    const sensorStatuses = {
      corrente: normalizeSensorStatus(data.estados.corrente),
      vibracao: normalizeSensorStatus(data.estados.vibracao),
      som: normalizeSensorStatus(data.estados.som),
      temperatura: normalizeSensorStatus(data.estados.temperatura),
    };
    updateSensorReadings({
      sensorStatuses,
      vibrationRms,
      vibrationFrequency,
      soundDb,
      temperatureC,
      riskScore,
      trend,
    });
    updateGauge(amps);
    updateStatus(status);
    updatedAt.textContent = `Última consulta: ${new Date().toLocaleTimeString("pt-BR")}`;
    setConnection("online", "Conectado");
  } catch (error) {
    setConnection(connectionState, connectionStatusLabel);
    errorMessage.textContent = error.message || "Não foi possível ler os dados do Firebase.";
    errorMessage.hidden = false;
  } finally {
    window.setTimeout(refreshData, POLL_INTERVAL_MS);
  }
}

refreshData();
