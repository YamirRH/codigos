// --- BIBLIOTECAS ---
#include <Wire.h>     // Para I2C (OLED y RTC)
#include "RTClib.h"   // Para Reloj DS3231
#include <Adafruit_GFX.h>       // Gráficos OLED
#include <Adafruit_SSD1306.h>   // Driver OLED
#include <DHT.h>      // Para Sensor DHT11
#include <SPI.h>      // Para SD Card
#include <FS.h>       // Para sistema de archivos SD
#include <SD.h>       // Para SD Card
#include <math.h>     // Para cálculos psicrométricos (pow, log, exp)

// --- DEFINICIONES DE PINES ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDRESS 0x3C

#define DHTPIN 32       // Pin D32 (Sensor Tbs2/phi2)
#define DHTTYPE DHT11

#define TBS_PIN 35      // Pin D35 (Bulbo Seco)
#define TBH_PIN 34      // Pin D34 (Bulbo Húmedo)

#define SD_CS_PIN 5     // Pin D5 para CS

// --- CONSTANTES DEL PROYECTO ---
#define ALTITUD_Z 2250.0    // ¡IMPORTANTE! Ajusta esto a tu altitud en metros

// --- CONSTANTES DEL TERMISTOR ---
#define THERMISTORNOMINAL 100000.0
#define TEMPERATURENOMINAL 25.0
#define BCOEFFICIENT 4000.0
#define SERIESRESISTOR 100000.0
#define ADC_RESOLUTION 4095.0

// --- OBJETOS GLOBALES ---
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
RTC_DS3231 rtc;
DHT dht(DHTPIN, DHTTYPE);

// --- VARIABLES GLOBALES (usando double para precisión) ---
double total_tbs = 0.0;
double total_tbh = 0.0;
double total_t_dht = 0.0;
double total_h_dht = 0.0;
int sampleCount = 0;

double P_atm; // Presión atmosférica (calculada en setup)

unsigned long lastSampleTime = 0;
unsigned long lastLogTime = 0;
const long sampleInterval = 2000;  // 2 segundos
const long logInterval = 600000;
; // 10 minutos (10 * 60 * 1000 ms)

double current_tbs, current_tbh, current_t_dht, current_h_dht;

// =================================================================
// FUNCIÓN SETUP
// =================================================================
void setup() {
  Serial.begin(115200);

  // ... (Inicio de Pantalla, RTC y DHT sin cambios) ...
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println(F("Fallo al iniciar SSD1306"));
    for (;;);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("Iniciando...");
  display.display();

  if (!rtc.begin()) {
    display.println("Error: No hay RTC");
    Serial.println("No se encontro el RTC");
    display.display();
    for (;;);
  }
  display.println("RTC OK");
  display.display();
  delay(500);

  if (rtc.lostPower()) {
    display.println("Ajustando hora...");
    display.display();
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  dht.begin();
  display.println("DHT OK");
  display.display();
  delay(500);

  // 4. Iniciar Tarjeta SD
  if (!SD.begin(SD_CS_PIN)) {
    display.println("Error: SD Card");
    Serial.println("Fallo al iniciar SD Card");
    display.display();
    for (;;);
  }
  display.println("SD Card OK");
  display.display();
  delay(500);
  
  // --- ENCABEZADO DEL CSV (MODIFICADO) ---
  if (!SD.exists("/datalog.txt")) {
    Serial.println("Creando datalog.txt con encabezado...");
    File dataFile = SD.open("/datalog.txt", FILE_WRITE);
    if (dataFile) {
      // Formato CSV (Comma Separated Values)
      dataFile.println("Timestamp,Tbs_C,Tbh_C,Tbs2_C,phi2_%,P_atm_Pa,Pvs_Pa,Pv_Pa,W_kgkg,Ws_kgkg,phi_%,Veh_m3kg,Tpr_C,h_kJkg");
      dataFile.close();
    }
  }

  // Calculamos la presión atmosférica una vez
  P_atm = 101325.0 * pow((1.0 - 2.25577e-5 * ALTITUD_Z), 5.2259);
  Serial.print("Presion Atmosferica calculada: ");
  Serial.print(P_atm);
  Serial.println(" Pa");

  Serial.println("Sistema listo.");
  display.clearDisplay();
  display.println("Sistema Listo.");
  display.print("P_atm: ");
  display.print(P_atm, 0);
  display.println(" Pa");
  display.display();
  delay(1000);
}

// =================================================================
// FUNCIÓN LOOP (Sin cambios)
// =================================================================
void loop() {
  unsigned long currentTime = millis();

  if (currentTime - lastSampleTime >= sampleInterval) {
    lastSampleTime = currentTime; 
    readAllSensors();
    
    if (!isnan(current_t_dht) && !isnan(current_h_dht)) { 
      total_tbs += current_tbs;
      total_tbh += current_tbh;
      total_t_dht += current_t_dht;
      total_h_dht += current_h_dht;
      sampleCount++;
    }
    updateDisplay();
  }

  if (currentTime - lastLogTime >= logInterval) {
    lastLogTime = currentTime; 
    logDataToSD();
  }
}

// =================================================================
// --- FUNCIONES AUXILIARES (MODIFICADAS) ---
// =================================================================

// Port de funciones psicrométricas de Python
void MPvs(double T, double* coef);
double Pvs(double Tk, double* coef);
double Ws(double P, double Pvs_in);
double h(double T, double W_in);
double W_from_h_Tbs(double h_in, double Tbs);
double Pv_from_W_P(double W_in, double P);
double Tpr(double T, double Pv_in);
double Veh(double Tk, double P, double W_in);
// --- FIN Port de funciones ---

/**
 * Lee los sensores y guarda en variables "current"
 */
void readAllSensors() {
  current_h_dht = dht.readHumidity();
  current_t_dht = dht.readTemperature();
  current_tbs = readThermistor(TBS_PIN);
  current_tbh = readThermistor(TBH_PIN);

  // Imprime en Serial para depuración
  Serial.print(F("Tbs: ")); Serial.print(current_tbs, 1);
  Serial.print(F(" *C, Tbh: ")); Serial.print(current_tbh, 1);
  Serial.print(F(" *C, T_dht: ")); Serial.print(current_t_dht, 1);
  Serial.print(F(" *C, H_dht: ")); Serial.print(current_h_dht, 1);
  Serial.println(F(" %"));
}

/**
 * Actualiza la pantalla OLED
 */
void updateDisplay() {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(1);

  DateTime now = rtc.now();
  String timeStr = (now.hour() < 10 ? "0" : "") + String(now.hour()) + ":" +
                   (now.minute() < 10 ? "0" : "") + String(now.minute()) + ":" +
                   (now.second() < 10 ? "0" : "") + String(now.second());
  display.setTextSize(2);
  display.println(timeStr);
  display.setTextSize(1);
  
  display.print("Tbs: "); display.print(current_tbs, 1);
  display.println(" C");
  display.print("Tbh: "); display.print(current_tbh, 1);
  display.println(" C");
  display.print("T2:  "); display.print(current_t_dht, 1);
  display.println(" C");
  display.print("H2:  "); display.print(current_h_dht, 1);
  display.println(" %");
  
  display.display();
}

/**
 * ¡¡FUNCIÓN MODIFICADA!!
 * Calcula promedios, todas las propiedades psicrométricas, y guarda en SD
 */
void logDataToSD() {
  if (sampleCount > 0) { // Evita división por cero
    // 1. Calcular Promedios de las lecturas
    double avg_tbs = total_tbs / sampleCount;
    double avg_tbh = total_tbh / sampleCount;
    double avg_t_dht = total_t_dht / sampleCount;
    double avg_h_dht = total_h_dht / sampleCount;

    // --- INICIO DE CÁLCULOS PSICROMÉTRICOS ---
    // Basado en Tbs y Tbh medidos
    
    double coef[7]; // Arreglo para guardar coeficientes

    // 1. Propiedades en Tbh (saturado)
    double Tbh_K = avg_tbh + 273.15;
    MPvs(avg_tbh, coef);
    double Pvs_bh = Pvs(Tbh_K, coef); // Pvs en Tbh
    double Ws_bh = Ws(P_atm, Pvs_bh); // Ws en Tbh
    double h_real = h(avg_tbh, Ws_bh); // Entalpía (constante)

    // 2. Propiedades en Tbs
    double Tbs_K = avg_tbs + 273.15;
    MPvs(avg_tbs, coef);
    double Pvs_real = Pvs(Tbs_K, coef); // Pvs en Tbs
    double Ws_real = Ws(P_atm, Pvs_real); // Ws en Tbs (límite de saturación)

    // 3. Calcular W real usando la entalpía
    double W_real = W_from_h_Tbs(h_real, avg_tbs);

    // 4. Calcular Pv real
    double Pv_real = Pv_from_W_P(W_real, P_atm);

    // 5. Calcular Propiedades finales
    double phi_real = (Pv_real / Pvs_real) * 100.0; // Humedad Relativa (%)
    double Tpr_real = Tpr(avg_tbs, Pv_real);       // Temp. Punto de Rocío
    double Veh_real = Veh(Tbs_K, P_atm, W_real);  // Volumen Específico
    
    // --- FIN DE CÁLCULOS PSICROMÉTRICOS ---

    // 2. Obtener Timestamp (Formato YYYY-MM-DD HH:MM:SS)
    DateTime now = rtc.now();
    char timestamp[32];
    // Formato de la imagen: YYYY:MM:DD HH:MM:SS
    // El PDF (fuente 14) es YYYY:MM:DD HH:MM:SS
    // Tu código anterior era YYYY-MM-DD,HH:MM:SS
    // Usaremos el formato del PDF/imagen con un espacio
    sprintf(timestamp, "%04d-%02d-%02d, %02d:%02d:%02d",
            now.year(), now.month(), now.day(),
            now.hour(), now.minute(), now.second());

    // 3. Crear la línea de datos (formato CSV)
    String dataString = String(timestamp) + ", " +
                        String(avg_tbs, 2) + ", " +
                        String(avg_tbh, 2) + ", " +
                        String(avg_t_dht, 2) + ", " +
                        String(avg_h_dht, 2) + ", " +
                        // --- Nuevas propiedades ---
                        String(P_atm, 2) + ", " +
                        String(Pvs_real, 2) + ", " +
                        String(Pv_real, 2) + ", " +
                        String(W_real, 6) + ", " +     // W es muy pequeño
                        String(Ws_real, 6) + ", " +    // Ws es muy pequeño
                        String(phi_real, 2) + ", " +
                        String(Veh_real, 3) + ", " +
                        String(Tpr_real, 2) + ", " +
                        String(h_real, 2); // h en kJ/kg (1.006 * T)

    // 4. Abrir, escribir y cerrar el archivo
    File dataFile = SD.open("/datalog.txt", FILE_APPEND);
    if (dataFile) {
      dataFile.println(dataString);
      dataFile.close();
      Serial.println(F("DATOS GUARDADOS EN SD:"));
      Serial.println(dataString);
    } else {
      Serial.println(F("Error al abrir datalog.txt para escribir"));
      display.clearDisplay();
      display.setCursor(0,0);
      display.println("ERROR AL GUARDAR");
      display.println("EN TARJETA SD");
      display.display();
    }

    // 5. Resetear los acumuladores
    total_tbs = 0.0;
    total_tbh = 0.0;
    total_t_dht = 0.0;
    total_h_dht = 0.0;
    sampleCount = 0;

  } else {
    Serial.println(F("No hay muestras para guardar (posible error de DHT)."));
  }
}

/**
 * Lee el termistor (sin cambios)
 */
double readThermistor(int pin) {
  int adcVal = analogRead(pin);
  if (adcVal == 0) return -273.15; // Evitar división por cero

  double resistance = SERIESRESISTOR * ( (ADC_RESOLUTION / (double)adcVal) - 1.0 );
  double steinhart;
  steinhart = resistance / THERMISTORNOMINAL;     // (R/Ro)
  steinhart = log(steinhart);                  // ln(R/Ro)
  steinhart /= BCOEFFICIENT;                   // 1/B * ln(R/Ro)
  steinhart += 1.0 / (TEMPERATURENOMINAL + 273.15); // + (1/To)
  steinhart = 1.0 / steinhart;                 // Invertir
  steinhart -= 273.15;                         // convertir Kelvin a Celsius

  return steinhart;
}


// =================================================================
// --- FUNCIONES PSICROMÉTRICAS (Portadas de Python) ---
// =================================================================

/**
 * @brief Obtiene los coeficientes para Pvs según la temperatura
 * @param T Temperatura en Celsius
 * @param coef Puntero a un array de 7 doubles donde se guardarán los coeficientes
 */
void MPvs(double T, double* coef) {
  if (-100.0 <= T && T < 0.0) {
    coef[0] = -5.6745359e3;
    coef[1] = 6.3925247;
    coef[2] = -9.677843e-3;
    coef[3] = 6.2215701e-7;
    coef[4] = 2.0747825e-9;
    coef[5] = -9.484024e-13;
    coef[6] = 4.1635019;
  } else if (0.0 <= T && T < 200.0) {
    coef[0] = -5.8002206e3;
    coef[1] = 1.3914993;
    coef[2] = -4.8640239e-2;
    coef[3] = 4.1764768e-5;
    coef[4] = -1.4452093e-8;
    coef[5] = 0.0;
    coef[6] = 6.5459673;
  }
}

/**
 * @brief Calcula la Presión de Vapor de Saturación (Pvs)
 * @param Tk Temperatura en Kelvin
 * @param coef Array de 7 coeficientes de MPvs
 * @return Pvs en Pascales (Pa)
 */
double Pvs(double Tk, double* coef) {
  return exp(coef[0] / Tk + coef[1] + coef[2] * Tk + coef[3] * pow(Tk, 2) +
             coef[4] * pow(Tk, 3) + coef[5] * pow(Tk, 4) + coef[6] * log(Tk));
}

/**
 * @brief Calcula la Razón de Humedad de Saturación (Ws)
 * @param P Presión atmosférica (Pa)
 * @param Pvs_in Presión de vapor de saturación (Pa)
 * @return Ws (kg_agua / kg_aire_seco)
 */
double Ws(double P, double Pvs_in) {
  return 0.621945 * (Pvs_in / (P - Pvs_in));
}

/**
 * @brief Calcula la Entalpía (h)
 * @param T Temperatura (C)
 * @param W_in Razón de humedad (kg/kg)
 * @return Entalpía (kJ / kg_aire_seco)
 */
double h(double T, double W_in) {
  return 1.006 * T + W_in * (2501.0 + 1.805 * T);
}

/**
 * @brief Calcula W (Razón de humedad) conociendo la entalpía y Tbs
 * (Inverso de la función h)
 */
double W_from_h_Tbs(double h_in, double Tbs) {
  return (h_in - 1.006 * Tbs) / (2501.0 + 1.805 * Tbs);
}

/**
 * @brief Calcula Pv (Presión de Vapor) conociendo W y P
 * (Inverso de la función W)
 */
double Pv_from_W_P(double W_in, double P) {
  return (W_in * P) / (0.621945 + W_in);
}

/**
 * @brief Calcula la Temperatura de Punto de Rocío (Tpr)
 * @param T Temperatura (C)
 * @param Pv_in Presión de vapor (Pa)
 * @return Tpr (C)
 */
double Tpr(double T, double Pv_in) {
  if (Pv_in <= 0) return -273.15; // Evitar log(0)
  
  double log_Pv = log(Pv_in);
  if (-60.0 <= T && T < 0.0) {
    return (-60.45 + 7.0322 * log_Pv + 0.37 * pow(log_Pv, 2));
  } else if (0.0 <= T && T < 70.0) {
    return (-35.957 - 1.8726 * log_Pv + 1.1689 * pow(log_Pv, 2));
  }
  return -273.15; // Fuera de rango
}

/**
 * @brief Calcula el Volumen Específico Húmedo (Veh)
 * @param Tk Temperatura (K)
 * @param P Presión atmosférica (Pa)
 * @param W_in Razón de humedad (kg/kg)
 * @return Veh (m^3 / kg_aire_seco)
 */
double Veh(double Tk, double P, double W_in) {
  return ((287.055 * (Tk)) / P) * ((1.0 + 1.6078 * W_in) / (1.0 + W_in));
}