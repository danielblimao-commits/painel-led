#include <IRremote.hpp>
#include <math.h>

// =====================================================
// PINOS
// =====================================================
const int irPin = 2;
const int soundPin = A0;
const int latchPin = 10;
const int clockPin = 13;
const int dataPin = 11;

// =====================================================
// CONTROLE REMOTO NEC
// =====================================================
const uint8_t comandoEfeito0 = 0x45;
const uint8_t comandoEfeito1 = 0x46;
const uint8_t comandoEfeito2 = 0x47;
// 0 = Classico
// 1 = Radar
// 2 = Onda Animada
int currentEffect = 0;

// =====================================================
// REGISTRADORES 74HC595
// =====================================================
byte registradores[3] = {0, 0, 0};

// =====================================================
// QUATRO TORRES
// =====================================================
int alturas[4] = {0, 0, 0, 0};
float volumeSuavizado = 0;

// =====================================================
// CONTROLE DO RADAR
// =====================================================
// Posição atual do radar: torres 0 a 3
int radarPosicao = 0;
// Direção: 1 = ida / -1 = volta
int radarDirecao = 1;
// Última torre visitada
int radarAnterior = -1;
// Controle de velocidade
unsigned long radarUltimoMovimento = 0;

// =====================================================
// CALIBRAÇÃO DO SENSOR
// =====================================================
int valorRepouso = 211;
const int LIMIAR_SOM = 4;
const int MAX_SOM = 45;
const unsigned long TEMPO_AMOSTRAGEM = 20;

// =====================================================
// CONTROLE DE TEMPO
// =====================================================
unsigned long ultimaAtualizacao = 0;
const unsigned long intervaloAtualizacao = 35;

// =====================================================
// ENVIO AOS 74HC595
// =====================================================
void atualizarRegistradores() {
  digitalWrite(latchPin, LOW);
  // Primeiro o registrador mais distante
  shiftOut(dataPin, clockPin, MSBFIRST, registradores[2]);
  shiftOut(dataPin, clockPin, MSBFIRST, registradores[1]);
  shiftOut(dataPin, clockPin, MSBFIRST, registradores[0]);
  digitalWrite(latchPin, HIGH);
}

// =====================================================
// APAGAR TODOS OS LEDS
// =====================================================
void apagarTodos() {
  registradores[0] = 0;
  registradores[1] = 0;
  registradores[2] = 0;
}

// =====================================================
// CONTROLAR LED INDIVIDUALMENTE
// =====================================================
void definirLED(int numero, bool ligado) {
  int indice = numero - 1;
  int chip = indice / 8;
  int saida = indice % 8;
  if (ligado) {
    registradores[chip] |= (1 << saida);
  } else {
    registradores[chip] &= ~(1 << saida);
  }
}

// =====================================================
// MOSTRAR AS QUATRO TORRES
// =====================================================
void mostrarTorres() {
  apagarTodos();
  for (int torre = 0; torre < 4; torre++) {
    for (int linha = 0; linha < 5; linha++) {
      int numeroLED = (torre * 5) + linha + 1;
      if (linha < alturas[torre]) {
        definirLED(numeroLED, true);
      }
    }
  }
  atualizarRegistradores();
}

// =====================================================
// CALIBRAÇÃO AUTOMÁTICA DO REPOUSO
// =====================================================
void calibrarSensor() {
  Serial.println();
  Serial.println("Calibrando o silencio do ambiente...");
  Serial.println("Fique em silencio por 1 segundo.");
  long somaLeituras = 0;
  for (int i = 0; i < 100; i++) {
    somaLeituras += analogRead(soundPin);
    delay(10);
  }
  valorRepouso = somaLeituras / 100;
  Serial.print("Repouso calibrado: ");
  Serial.println(valorRepouso);
  Serial.println("Calibracao concluida!");
  Serial.println();
}

// =====================================================
// LEITURA DA INTENSIDADE DO SOM
// =====================================================
int lerIntensidadeSom() {
  int maiorDesvio = 0;
  unsigned long inicio = micros();
  while (micros() - inicio < TEMPO_AMOSTRAGEM * 1000UL) {
    int leitura = analogRead(soundPin);
    int desvio = abs(leitura - valorRepouso);
    if (desvio > maiorDesvio) {
      maiorDesvio = desvio;
    }
  }
  return maiorDesvio;
}

// =====================================================
// CALCULAR VOLUME
// =====================================================
int calcularVolume() {
  int intensidadeSom = lerIntensidadeSom();
  int volumeBruto = map(
    intensidadeSom,
    LIMIAR_SOM,
    MAX_SOM,
    0,
    5
  );
  volumeBruto = constrain(volumeBruto, 0, 5);
  // Subida rápida
  if (volumeBruto > volumeSuavizado) {
    volumeSuavizado +=
    (volumeBruto - volumeSuavizado) * 0.75;
  }
  // Descida gradual
  else {
    volumeSuavizado -= 0.30;
    if (volumeSuavizado < 0) {
      volumeSuavizado = 0;
    }
  }
  return constrain(
    (int)(volumeSuavizado + 0.5),
    0,
    5
  );
}

// =====================================================
// EFEITO 0 - CLÁSSICO
// =====================================================
void efeitoClassico(int volume) {
  alturas[0] = volume;
  alturas[1] = volume > 0 ? volume - 1 : 0;
  alturas[2] = volume;
  alturas[3] = volume > 1 ? volume - 1 : 0;
}

// =====================================================
// EFEITO 1 - RADAR
// =====================================================
void efeitoRadar(int volume) {
  unsigned long agora = millis();
  // Volume maior = radar mais rápido
  // Volume menor = radar mais lento
  unsigned long velocidadeRadar = map(
    volume,
    0,
    5,
    450,
    120
  );
  // Verifica se chegou a hora de movimentar o radar
  if (agora - radarUltimoMovimento >= velocidadeRadar) {
    radarUltimoMovimento = agora;
    // Guarda a posição anterior
    radarAnterior = radarPosicao;
    // Calcula a próxima posição
    int proximaPosicao = radarPosicao + radarDirecao;
    // Chegou à última torre: inverte o sentido
    if (proximaPosicao > 3 || proximaPosicao < 0) {
      radarDirecao *= -1;
      proximaPosicao = radarPosicao + radarDirecao;
    }
    radarPosicao = proximaPosicao;
  }
  // Apaga todas as alturas anteriores
  for (int i = 0; i < 4; i++) {
    alturas[i] = 0;
  }

  // =================================================
  // TORRE PRINCIPAL DO RADAR
  // =================================================
  // Mantém pelo menos um LED aceso,
  // mesmo quando não existe som.
  int alturaPrincipal = max(1, volume);
  alturas[radarPosicao] = alturaPrincipal;

  // =================================================
  // RASTRO LUMINOSO
  // =================================================
  // A torre anterior recebe uma iluminação menor.
  if (radarAnterior >= 0 && volume >= 2) {
    int alturaRastro = max(1, volume - 2);
    alturas[radarAnterior] = alturaRastro;
  }
}

// =====================================================
// EFEITO 2 - ONDA ANIMADA
// =====================================================
void efeitoOndaAnimada(int volume) {
  unsigned long agora = millis();
  float tempo = agora / 350.0;
  for (int i = 0; i < 4; i++) {
    float fase = tempo + (i * 1.35);
    float onda = (sin(fase) + 1.0) / 2.0;
    int nivel = (int)(volume * onda + 0.5);
    alturas[i] = constrain(nivel, 0, 5);
  }
}

// =====================================================
// CONTROLE REMOTO KY-022
// =====================================================
void lerControleRemoto() {
  if (IrReceiver.decode()) {
    if (!(IrReceiver.decodedIRData.flags &
        IRDATA_FLAGS_IS_REPEAT)) {
      if (
        IrReceiver.decodedIRData.protocol == NEC &&
        IrReceiver.decodedIRData.address == 0x00
      ) {
        uint8_t comando =
        IrReceiver.decodedIRData.command;
        bool efeitoSelecionado = false;
        if (comando == comandoEfeito0) {
          currentEffect = 0;
          Serial.println("Efeito 0 - Classico");
          efeitoSelecionado = true;
        }
        else if (comando == comandoEfeito1) {
          currentEffect = 1;
          Serial.println("Efeito 1 - Radar");
          efeitoSelecionado = true;
        }
        else if (comando == comandoEfeito2) {
          currentEffect = 2;
          Serial.println("Efeito 2 - Onda Animada");
          efeitoSelecionado = true;
        }
        // Reinicia o radar ao selecionar um efeito
        if (efeitoSelecionado) {
          radarPosicao = 0;
          radarDirecao = 1;
          radarAnterior = -1;
          radarUltimoMovimento = millis();
          for (int i = 0; i < 4; i++) {
            alturas[i] = 0;
          }
        }
      }
    }
    IrReceiver.resume();
  }
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  pinMode(latchPin, OUTPUT);
  pinMode(clockPin, OUTPUT);
  pinMode(dataPin, OUTPUT);
  pinMode(soundPin, INPUT);
  Serial.begin(9600);
  IrReceiver.begin(irPin, ENABLE_LED_FEEDBACK);
  apagarTodos();
  atualizarRegistradores();
  Serial.println("Equalizador VU Meter Iniciado!");
  delay(500);
  calibrarSensor();
}

// =====================================================
// LOOP PRINCIPAL
// =====================================================
void loop() {
  // 1. Controle remoto
  lerControleRemoto();
  // 2. Leitura do sensor
  int volumeGeral = calcularVolume();
  // 3. Atualização dos efeitos
  if (millis() - ultimaAtualizacao >= intervaloAtualizacao) {
    ultimaAtualizacao = millis();
    if (currentEffect == 0) {
      efeitoClassico(volumeGeral);
    }
    else if (currentEffect == 1) {
      efeitoRadar(volumeGeral);
    }
    else if (currentEffect == 2) {
      efeitoOndaAnimada(volumeGeral);
    }
    // 4. Atualizar LEDs
    mostrarTorres();
    // 5. Monitor Serial
    Serial.print("Repouso: ");
    Serial.print(valorRepouso);
    Serial.print(" | Volume: ");
    Serial.print(volumeGeral);
    Serial.print(" | Torres: ");
    for (int i = 0; i < 4; i++) {
      Serial.print(alturas[i]);
      Serial.print(" ");
    }
    Serial.println();
  }
}
