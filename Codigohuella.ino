/* ESP32 + AS608 + LCD I2C + Botón (solo para enroll)
   - Startup: "Sensor listo"
   - Botón (GPIO4): al presionar -> entra en modo ENROLL (2 lecturas) y guarda nueva ID
   - Modo normal: huella válida -> relé ON por 3s -> relé OFF
   - Relé inicia en estado BLOQUEADO (cerrado)
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_Fingerprint.h>

// ----------------- CONFIG -----------------
const int RELAY_PIN = 15;          // pin del relé
const int ENROLL_BUTTON_PIN = 4;   // botón para entrar a modo registro

// ⚠️ Tu módulo es ACTIVO en nivel BAJO
const bool RELAY_ACTIVE_HIGH = false;
const int RELAY_ACTIVE_LEVEL   = (RELAY_ACTIVE_HIGH ? HIGH : LOW);
const int RELAY_INACTIVE_LEVEL = (RELAY_ACTIVE_HIGH ? LOW  : HIGH);

const unsigned long RELAY_ON_MS = 3000UL; // tiempo abierto (ms)

// UART2 (ESP32) <-> Sensor
HardwareSerial fingerSerial(2);
const int FINGER_RX_PIN = 16; // RX2 del ESP32 <- TX del sensor
const int FINGER_TX_PIN = 17; // TX2 del ESP32 -> RX del sensor
Adafruit_Fingerprint finger = Adafruit_Fingerprint(&fingerSerial);

// LCD I2C
LiquidCrystal_I2C lcd(0x27, 16, 2); // cambia 0x27 por 0x3F si tu LCD usa esa dirección

// Baudios a probar (AS608 normalmente 57600)
const uint32_t baud_rates[] = {57600, 115200, 9600};
const int NUM_BAUDS = sizeof(baud_rates) / sizeof(uint32_t);

// variables
uint16_t templateCount = 0;
int nextFingerprintID = 1;

// -------------- FUNCIONES ---------------
void lockDoorImmediate() {
  digitalWrite(RELAY_PIN, RELAY_INACTIVE_LEVEL); // puerta bloqueada
}

void openDoorPulse() {
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LEVEL);   // abrir
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("ACCESO CONCEDIDO");
  lcd.setCursor(0,1);
  lcd.print("Puerta Abierta");
  delay(RELAY_ON_MS);
  digitalWrite(RELAY_PIN, RELAY_INACTIVE_LEVEL); // volver a bloquear
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Puerta Cerrada");
  delay(700);
}

// Enrolamiento (2 lecturas)
uint8_t enrollFinger(uint8_t id) {
  uint8_t p;

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Registrar ID:");
  lcd.print(id);
  lcd.setCursor(0,1);
  lcd.print("Ponga dedo 1");

  // Primera lectura
  while (true) {
    p = finger.getImage();
    if (p == FINGERPRINT_OK) break;
    if (p == FINGERPRINT_PACKETRECIEVEERR) return p;
  }

  p = finger.image2Tz(1);
  if (p != FINGERPRINT_OK) return p;

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Retire dedo...");
  delay(1000);
  while (finger.getImage() != FINGERPRINT_NOFINGER) delay(20);

  // Segunda lectura
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Ponga dedo 2");
  while (true) {
    p = finger.getImage();
    if (p == FINGERPRINT_OK) break;
    if (p == FINGERPRINT_PACKETRECIEVEERR) return p;
  }

  p = finger.image2Tz(2);
  if (p != FINGERPRINT_OK) return p;

  p = finger.createModel();
  if (p == FINGERPRINT_ENROLLMISMATCH) {
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("No coinciden");
    delay(1300);
    return p;
  } else if (p != FINGERPRINT_OK) {
    return p;
  }

  p = finger.storeModel(id);
  if (p == FINGERPRINT_OK) {
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Registro OK!");
    lcd.setCursor(0,1);
    lcd.print("ID:");
    lcd.print(id);
    delay(1200);
    return p;
  } else {
    return p;
  }
}

// Buscar huella
int getFingerprintID() {
  uint8_t p = finger.getImage();
  if (p != FINGERPRINT_OK) return -1;

  p = finger.image2Tz();
  if (p != FINGERPRINT_OK) return -1;

  p = finger.fingerFastSearch();
  if (p == FINGERPRINT_OK) {
    return finger.fingerID;
  } else {
    return -1;
  }
}

// Inicializar sensor
bool initializeFingerprintSensor() {
  for (int i = 0; i < NUM_BAUDS; i++) {
    uint32_t b = baud_rates[i];
    fingerSerial.begin(b, SERIAL_8N1, FINGER_RX_PIN, FINGER_TX_PIN);
    delay(200);
    finger.begin(b);
    if (finger.verifyPassword()) {
      if (b != 57600) {
        finger.setBaudRate(57600);
        fingerSerial.begin(57600, SERIAL_8N1, FINGER_RX_PIN, FINGER_TX_PIN);
        finger.begin(57600);
        delay(200);
      }
      return true;
    }
    delay(150);
  }
  return false;
}

// --------------- SETUP ----------------
void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(ENROLL_BUTTON_PIN, INPUT_PULLUP);

  // asegurar cerradura bloqueada al inicio
  lockDoorImmediate();

  // LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Sensor listo");
  lcd.setCursor(0,1);
  lcd.print("Esperando...");

  // Inicializar sensor
  if (!initializeFingerprintSensor()) {
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Sensor NO");
    lcd.setCursor(0,1);
    lcd.print("Encontrado");
    Serial.println("Sensor NO encontrado. Revisa cableado.");
    while (1) delay(100);
  }

  // Plantillas
  if (finger.getTemplateCount() == FINGERPRINT_OK) {
    templateCount = finger.templateCount;
    nextFingerprintID = (templateCount == 0) ? 1 : (templateCount + 1);
  } else {
    templateCount = 0;
    nextFingerprintID = 1;
  }

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Presiona boton");
  lcd.setCursor(0,1);
  lcd.print("para registrar");
  delay(800);
}

// ---------------- LOOP ----------------
void loop() {
  // Botón presionado (INPUT_PULLUP → LOW cuando presionado)
  if (digitalRead(ENROLL_BUTTON_PIN) == LOW) {
    delay(50); // debounce
    if (digitalRead(ENROLL_BUTTON_PIN) == LOW) {
      lockDoorImmediate(); // bloquear mientras registra

      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Registrando ID:");
      lcd.print(nextFingerprintID);
      lcd.setCursor(0,1);
      lcd.print("Espere...");
      delay(700);

      uint8_t res = enrollFinger(nextFingerprintID);
      if (res == FINGERPRINT_OK) {
        templateCount++;
        nextFingerprintID++;
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Registro OK");
        lcd.setCursor(0,1);
        lcd.print("Total:");
        lcd.print(templateCount);
        delay(1200);
      } else {
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Registro Fallo");
        lcd.setCursor(0,1);
        lcd.print("Codigo:");
        lcd.print(res);
        delay(1500);
      }

      while (digitalRead(ENROLL_BUTTON_PIN) == LOW) delay(50); // esperar soltar botón

      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Modo normal");
      lcd.setCursor(0,1);
      lcd.print("Ponga huella");
      delay(600);
    }
  }

  // Modo normal
  if (templateCount > 0) {
    int id = getFingerprintID();
    if (id > 0) {
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Huella ID:");
      lcd.print(id);
      lcd.setCursor(0,1);
      lcd.print("Acceso OK");
      delay(250);

      openDoorPulse();

      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Para ingresar");
      lcd.setCursor(0,1);
      lcd.print("Ponga su huella");
      delay(300);
    }
  }

  delay(80);
}
