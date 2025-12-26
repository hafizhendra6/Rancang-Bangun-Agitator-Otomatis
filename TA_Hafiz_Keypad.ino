#include <HX711_ADC.h>
#include <LiquidCrystal_I2C.h>
#include "max6675.h"
#include <Wire.h>
#include <Keypad.h> 

// ================== Pin Setup ==================
const int HX_DT   = 3;  
const int HX_SCK  = 2;

const int thermoDO  = 8;
const int thermoCS  = 9;
const int thermoCLK = 10;

const int motorIN1 = 5;
const int motorIN2 = 6;
const int pwmPin   = 11;

const int relayPin = 7;

// ================== Inisialisasi Keypad 4x3 ==================
const byte ROWS = 4; 
const byte COLS = 3; 
char keys[ROWS][COLS] = {
  {'1','2','3'},
  {'4','5','6'},
  {'7','8','9'},
  {'*','0','#'}
};
byte rowPins[ROWS] = {A0, A1, A2, A3}; 
byte colPins[COLS] = {4, 12, 13}; 
Keypad customKeypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// ================== Objek ==================
HX711_ADC scale(HX_DT, HX_SCK);
MAX6675 thermocouple(thermoCLK, thermoCS, thermoDO);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ================== Variabel ==================
float weight = 0;
float lastWeight = 0;
float beratFinal = 0;
unsigned long lastWeightChange = 0;

float suhuBatasAtas = 45.0;  
float suhuBatasBawah = 40.0; 

bool countdownAktif = false;
bool siapPendingin  = false;
bool pendinginanAktif = false;

unsigned long waktuMulaiCountdown = 0;
const unsigned long durasiCountdown = 20000UL;
unsigned long waktuMulaiPendingin = 0;
unsigned long durasiPendinginan   = 0;
unsigned long lastPageSwitch = 0;
byte currentPage = 0;
const unsigned long pageInterval = 1500;

// ================== Util Tampilan (LCD & Serial) ==================
void splash(const char* line1, const char* line2, unsigned long ms = 2000) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(line1);
  lcd.setCursor(0, 1); lcd.print(line2);
  
  
  Serial.println("=======================");
  Serial.println(line1);
  Serial.println(line2);
  Serial.println("=======================");
  delay(ms);
}

void tampilkanUtama(float displayWeight, float suhu, const char* modeLabel) {
  char line1[17]; 
  char line2[17];
  char weightStr[8];
  if (displayWeight >= 1000) {
    dtostrf(displayWeight / 1000.0, 4, 2, weightStr); 
    strcat(weightStr, "k"); 
  } else {
    int bw = (int)displayWeight;
    if (bw > 9999) bw = 9999;
    sprintf(weightStr, "%dg", bw); 
  }
  sprintf(line1, "M:%s %s", modeLabel, weightStr);
  char tempStr[6];
  dtostrf(suhu, 4, 1, tempStr); 
  sprintf(line2, "Suhu:%sC", tempStr);
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(line1);
  lcd.setCursor(0, 1); lcd.print(line2);

  
  Serial.println("--- Status Utama ---");
  Serial.println(line1);
  Serial.println(line2);
  Serial.println("--------------------");
}

void tampilkanWaktuPendingin(unsigned long detikBerjalan) {
  char line1[17] = "M:Pending";
  char line2[17];
  unsigned int menit = detikBerjalan / 60;
  unsigned int detik = detikBerjalan % 60;
  sprintf(line2, "W:%02um%02us", menit, detik);
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(line1);
  lcd.setCursor(0, 1); lcd.print(line2);

  Serial.println("--- Pendinginan Berjalan ---");
  Serial.println(line1);
  Serial.println(line2);
  Serial.println("--------------------------");
}

void tampilkanCountdown(float displayWeight, float suhu, unsigned long sisaDetik) {
  char line1[17];
  char line2[17];
  char weightStr[8];
  if (displayWeight >= 1000) {
    dtostrf(displayWeight / 1000.0, 4, 2, weightStr);
    strcat(weightStr, "k");
  } else {
    int bw = (int)displayWeight;
    if (bw > 9999) bw = 9999;
    sprintf(weightStr, "%dg", bw);
  }
  sprintf(line1, "M:Countdown %s", weightStr);
  char tempStr[6];
  dtostrf(suhu, 4, 1, tempStr);
  sprintf(line2, "S:%sC T-%02lus", tempStr, sisaDetik);
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(line1);
  lcd.setCursor(0, 1); lcd.print(line2);

  Serial.println("--- Countdown ---");
  Serial.println(line1);
  Serial.println(line2);
  Serial.println("-----------------");
}

float getSuhuFromKeypad(const char* prompt) {
  String inputString = "";
  float suhuValue = 0;

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(prompt);
  lcd.setCursor(0, 1); lcd.print(">"); 
  
  Serial.println(prompt); 

  while (true) {
    char key = customKeypad.getKey();
    
    if (key) {
      if (key >= '0' && key <= '9') {
        inputString += key;
        lcd.print(key);
        Serial.print(key); 
      }
      if (key == '*') {
        inputString = "";
        lcd.clear();
        lcd.setCursor(0, 0); lcd.print(prompt);
        lcd.setCursor(0, 1); lcd.print(">");
        Serial.println("\n[INPUT DIBERSIHKAN]"); 
      }
      if (key == '#') { 
        if (inputString.length() > 0) {
          suhuValue = inputString.toFloat();
          lcd.clear();
          lcd.setCursor(0, 0); lcd.print("Suhu Disimpan:");
          lcd.setCursor(0, 1); lcd.print(suhuValue);
          
          Serial.print("\n[SUHU DISIMPAN]: "); 
          Serial.println(suhuValue);
          
          delay(1500);
          return suhuValue;
        }
      }
    }
  }
}

// ================== Setup ==================
void setup() {
  pinMode(relayPin, OUTPUT);
  pinMode(motorIN1, OUTPUT);
  pinMode(motorIN2, OUTPUT);
  pinMode(pwmPin, OUTPUT);

  digitalWrite(relayPin, LOW);
  digitalWrite(motorIN1, LOW);
  digitalWrite(motorIN2, LOW);
  analogWrite(pwmPin, 0);

  Serial.begin(9600); 

  Wire.begin();                 
  Wire.setClock(100000);        

  lcd.begin(16,2);
  lcd.backlight();
  splash("SISTEM BIJI KOPI", "  Inisialisasi", 2500); 

  suhuBatasAtas = getSuhuFromKeypad("Set Suhu Nyala:");
  suhuBatasBawah = getSuhuFromKeypad("Set Suhu Mati:");
  
  Serial.println("Inisialisasi HX711...");
  scale.begin();
  unsigned long stabilizingtime = 2000;
  boolean tare = true;
  scale.start(stabilizingtime, tare);
  
  if (scale.getTareTimeoutFlag()) {
    splash("ERROR HX711", "Cek koneksi pin");
    while(1);
  } else {
    Serial.println("Startup HX711 selesai.");
  }
  
  scale.setCalFactor(-45.7500); 
  
  lcd.clear();
}

// ================== Loop ==================
void loop() {
  // ... (Logika loop Anda SAMA PERSIS seperti sebelumnya, tidak ada perubahan) ...
  
  scale.update();
  float suhu = thermocouple.readCelsius();

  // ====== FASE 1: TIMBANG ======
  if (!countdownAktif && !siapPendingin && !pendinginanAktif) {
    weight = scale.getData();

    if (abs(weight - lastWeight) > 2) {
      lastWeightChange = millis();
      lastWeight = weight;
    }

    if ((millis() - lastWeightChange > 5000) && weight > 20) {
      beratFinal = weight;
      splash("Stabil. Catat", "Mulai 20s...", 1200);
      countdownAktif = true;
      waktuMulaiCountdown = millis();
    } else {
      tampilkanUtama(weight, suhu, "Timbang");
    }
  }

  // ====== FASE 2: COUNTDOWN 20s ======
  if (countdownAktif) {
    unsigned long elapsed = millis() - waktuMulaiCountdown;
    if (elapsed >= durasiCountdown) {
      countdownAktif = false;
      siapPendingin = true;
      char msg[17];
      sprintf(msg, "Cek Suhu > %dC", (int)suhuBatasAtas);  
      splash("Countdown Selesai", msg, 900);
    } else {
      unsigned long sisa = (durasiCountdown - elapsed + 999) / 1000;
      tampilkanCountdown(beratFinal, suhu, sisa);
    }
  }

  // ====== FASE 3: SIAP PENDINGIN ======
  if (siapPendingin && !pendinginanAktif) {
    if (suhu >= suhuBatasAtas) {
      pendinginanAktif = true;
      waktuMulaiPendingin = millis();

      digitalWrite(relayPin, HIGH);
      digitalWrite(motorIN1, HIGH);
      digitalWrite(motorIN2, LOW);

      int pwm = 0;
      if (beratFinal >= 300 && beratFinal <= 500) {
        pwm = 90;
      } else if (beratFinal >= 800 && beratFinal <= 1000) {
        pwm = 77;
      } else if (beratFinal >= 1300 && beratFinal <= 1500) {
        pwm = 89;
      } else if (beratFinal >= 1800 && beratFinal <= 2000) {
        pwm = 102;
      } else {
        pwm = 90;
      }
      analogWrite(pwmPin, pwm);
    } else {
      tampilkanUtama(beratFinal, suhu, "Tunggu");
    }
  }

  // ====== FASE 4: PENDINGIN AKTIF ======
  if (pendinginanAktif) {
    unsigned long waktuBerjalan = (millis() - waktuMulaiPendingin) / 1000;
    
    Serial.print("DEBUG: Suhu saat ini: ");
    Serial.println(suhu);

    if (millis() - lastPageSwitch >= pageInterval) {
      lastPageSwitch = millis();
      currentPage = (currentPage + 1) % 2;
    }

    if (currentPage == 0) {
      tampilkanUtama(beratFinal, suhu, "Pending");
    } else {
      tampilkanWaktuPendingin(waktuBerjalan);
    }

    if (suhu <= suhuBatasBawah) {
      // ====== FASE 5: SELESAI PENDINGIN ======
      digitalWrite(relayPin, LOW);
      digitalWrite(motorIN1, LOW);
      digitalWrite(motorIN2, LOW);
      analogWrite(pwmPin, 0);

      pendinginanAktif = false;
      durasiPendinginan = (millis() - waktuMulaiPendingin) / 1000;
      unsigned int menit = durasiPendinginan / 60;
      unsigned int detik = durasiPendinginan % 60;

      char line1[17];
      char line2[17];
      snprintf(line1, sizeof(line1), "Pendingin Selesai");
      snprintf(line2, sizeof(line2), "W:%02um%02us", menit, detik);
      splash(line1, line2, 2500);

      splash("Biji siap ambil", "Terima kasih :)", 2500);

      // RESET SISTEM
      countdownAktif    = false;
      siapPendingin     = false;
      pendinginanAktif  = false;
      lastWeight        = 0;
      lastWeightChange  = 0;
      beratFinal        = 0;
      scale.tare();

      splash("SISTEM BIJI KOPI", "  Inisialisasi", 1800);
      lcd.clear();
      
      suhuBatasAtas = getSuhuFromKeypad("Set Suhu ATAS:"); 
      suhuBatasBawah = getSuhuFromKeypad("Set Suhu BAWAH:");
    }
  }

  delay(200);
}