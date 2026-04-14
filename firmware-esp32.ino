#include <ArduinoJson.h>
#include <ArduinoJson.hpp>

#include "Display_ST7789.h"
#include <Adafruit_ADS1X15.h>
#include <Adafruit_AHTX0.h>
#include "LVGL_Driver.h"
#include <Wire.h>
#include "ui.h"

#include <Adafruit_Sensor.h>
#include "Adafruit_TSL2591.h"
#include "Adafruit_TCS34725.h"
#include "Adafruit_seesaw.h"
#include <Adafruit_BMP280.h>

#include <WiFi.h>
#include <WiFiUDP.h>
#include "esp_wifi.h"
#include "esp_event.h"

#define BAT_PIN 0

#define MAX_CLIENTS 255

#if BOARD_TYPE == BOARD_TYPE_TOUCH && defined(ARDUINO_ESP32C6_DEV)

#define SDA_PIN 18
#define SCL_PIN 19

#elif BOARD_TYPE == BOARD_TYPE_TOUCH && defined(ARDUINO_ESP32C3_DEV)

#define SDA_PIN 41
#define SCL_PIN 42

#else

#define SDA_PIN 9
#define SCL_PIN 18

#endif

#define ADDR_TEMP_HUM   0x38    // sensor temp/hum 
#define ADDR_LUX_COLOR  0x29    // sensor de luz y color 
//#define ADDR_SOIL       0x48    // sensor analógico humedad suelo I2C 
#define ADDR_TDS        0x49    // sensor de TDS
#define ADDR_RAIN       0x4B    // sensor de lluvia //4A originalmente
#define ADDR_SEESAW     0x36    // sensor humedad Seesaw 
#define ADDR_PRESS      0x76    // sensor de presion 

static uint8_t valid_addresses[] = {
  ADDR_TEMP_HUM,
  ADDR_LUX_COLOR,
  ADDR_TDS,
  ADDR_RAIN,
  ADDR_SEESAW,
  ADDR_PRESS
};

#define QR_TIMEOUT_MS   5000    // tiempo que se muestra la pantalla de QR con SSID
#define QR_FORMAT_STR   "WIFI:T:WPA;S:%s;P:%s;;"

Adafruit_TSL2591 tsl = Adafruit_TSL2591(2591);
//Adafruit_ADS1115 ADS_SOIL;
Adafruit_ADS1115 ADS_TDS;
Adafruit_ADS1115 ADS_RAIN;
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;
Adafruit_seesaw ss;
Adafruit_TCS34725 tcs = Adafruit_TCS34725(TCS34725_INTEGRATIONTIME_614MS, TCS34725_GAIN_1X);

float tdsCompensationTemperature = 15;
float tdsCorrectionFactor = 1.668;
int maxTDSppmValue = 1000;
int minTDSppmValue = 0;
int thresholdppmValue = 5;

//Red WiFi
const char* ssid_format_str = "kimel_%x";
const char* password = "12345678";

bool isClientConnected[MAX_CLIENTS];
esp_ip4_addr_t assignedIP[MAX_CLIENTS];
uint64_t clientMAC[MAX_CLIENTS];

IPAddress broadcastIP(192, 168, 4, 255);
const int udpPort = 12345;

WiFiUDP udp;

uint8_t lastAddress = 0;
uint8_t lastAddressIndex = 0;

StaticJsonDocument<1024> doc; // Adjust capacity as needed
JsonArray dataArray = doc.to<JsonArray>();

void setup()
{       
  Serial.begin(115200);
  // Espera a que el puerto abra
  unsigned long t0 = millis();
  while (!Serial && (millis() - t0 < 3000)) { /* wait up to 3s */ }

  Serial.println();
  Serial.println("Booting...");

  // Inicia I2C (orden correcto: SDA, SCL)
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);   // 100 kHz (estable)
  Wire.setTimeOut(50);     // evita bloqueos si el bus se queda colgado

  LCD_Init();
  Lvgl_Init();
  // showColorBars();
  ui_init();

  Serial.printf("Using LV_COLOR_16_SWAP == %d\n", LV_COLOR_16_SWAP);

  uint64_t chip_id = ESP.getEfuseMac();
  uint64_t masked_chip_id = (chip_id >> 40) & 0xffffff;
  char ssid[64];  // variable que almacena el ||+nombre final de la red (SSID)

  sprintf(ssid, ssid_format_str, masked_chip_id);

  Serial.println("Habilitando hotspot...");
  Serial.print("SSID: ");
  Serial.println(ssid);
  Serial.print("PASS: ");
  Serial.println(password);

  WiFi.softAP(ssid, password);
  showQRCode(ssid, password);

  Serial.print("IP del ESP32: ");
  Serial.println(WiFi.softAPIP());

  udp.begin(udpPort);

}

void showQRCode(const char * ssid, const char * password){
  char qr_data[64];

  lv_scr_load(ui_SSIDScreen);
  
  sprintf(qr_data, QR_FORMAT_STR, ssid, password);
  Serial.println(qr_data);
  /*Create a 100x100 QR code*/
  lv_obj_t * qr = lv_qrcode_create(lv_scr_act(), 172, lv_color_hex3(0x33f), lv_color_hex3(0xeef));

  /*Set data*/
  lv_qrcode_update(qr, qr_data, strlen(qr_data));

  lv_label_set_text(ui_SSIDVar, ssid);
  lv_label_set_text(ui_PASSVAR, password);

  lv_timer_handler(); /* let the GUI do its work */

  delay(QR_TIMEOUT_MS);

  lv_scr_load(ui_MainScreen);
}

bool is_valid_address(uint8_t addr) {
  for (uint8_t i = 0; i < sizeof(valid_addresses); i++) {
    if (valid_addresses[i] == addr) return true;
  }
  return false;
}

// Función para limpiar el bus I2C en caso de bloqueo
void i2c_clear_bus() {
  Serial.println("Attempting to clear I2C bus...");
  
  // Configura los pines como entrada
  pinMode(SDA_PIN, INPUT);
  pinMode(SCL_PIN, INPUT);
  delay(10);
  
  // Realiza 9 pulsos en SCL para limpiar cualquier transferencia incompleta
  for (int i = 0; i < 9; i++) {
    pinMode(SCL_PIN, OUTPUT);
    delayMicroseconds(5);
    pinMode(SCL_PIN, INPUT);
    delayMicroseconds(5);
  }
  
  // Realiza condición de STOP
  pinMode(SDA_PIN, OUTPUT);
  delayMicroseconds(5);
  pinMode(SCL_PIN, OUTPUT);
  delayMicroseconds(5);
  
  // Libera ambos pines
  pinMode(SCL_PIN, INPUT);
  delayMicroseconds(5);
  pinMode(SDA_PIN, INPUT);
  delay(10);
  
  // Reinicia el Wire
  Wire.end();
  delay(50);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  Wire.setTimeOut(50);
  
  Serial.println("I2C bus cleared");
}

uint8_t scanner(uint8_t startAddress){      //----------ESCANER I2C------------
  uint8_t error;
  int devicesFound = 0;
  uint8_t addressFound = 0;
  
  const unsigned long SCAN_TIMEOUT_MS = 500;

  Serial.println("Scanning...");
  
  // Limpia el bus antes de escanear
  i2c_clear_bus();
  delay(50);

  for (uint8_t address = startAddress; address < 127; address++) {
    unsigned long timeout = millis();
    
    Serial.printf("Starting transmission at addr = %x\n", address);
    Wire.beginTransmission(address);
    Serial.printf("Ending transmission at addr = %x\n", address);
    error = Wire.endTransmission(false); // no enviar STOP
    
    // Verifica timeout
    if (millis() - timeout > SCAN_TIMEOUT_MS) {
      Serial.printf("Timeout at address 0x%x\n", address);
      i2c_clear_bus();
      delay(50);
      continue;
    }

    if (error != 0) continue;
    
    Serial.print("I2C device found at address 0x");
    if (address < 16) Serial.print("0");
    Serial.println(address, HEX);

    if (!is_valid_address(address)) continue;
    Serial.print("I2C device found at address 0x");
    if (address < 16) Serial.print("0");
    Serial.print(address, HEX);
    Serial.println(" valid!");

    devicesFound++;
    addressFound = address;
    break;
  }

  if (devicesFound == 0){ 
    Serial.println("No I2C devices found");
  }
  return addressFound;
}

uint8_t scanner() {
  uint8_t curAddr, error;
  
  // Limpia el bus antes de escanear
  i2c_clear_bus();
  delay(50);

  for (uint8_t i = 0; i < sizeof(valid_addresses); i++) {
    curAddr = valid_addresses[i];
    
    // Timeout protection - evita bloqueos indefinidos
    unsigned long timeout = millis();
    const unsigned long SCAN_TIMEOUT_MS = 500; // 500ms timeout por dispositivo
    
    Serial.printf("Starting transmission at addr = %x\n", curAddr);
    Wire.beginTransmission(curAddr);
    Serial.printf("Ending transmission at addr = %x\n", curAddr);
    error = Wire.endTransmission(true); // STOP condition
    
    // Verifica timeout
    if (millis() - timeout > SCAN_TIMEOUT_MS) {
      Serial.printf("Timeout scanning address 0x%x\n", curAddr);
      i2c_clear_bus();
      delay(50);
      continue;
    }

    if (error != 0) {
      Serial.printf("No response at 0x%x (error=%d)\n", curAddr, error);
      continue;
    }
    
    Serial.print("I2C device found at address 0x");
    if (curAddr < 16) Serial.print("0");
    Serial.println(curAddr, HEX);

    if (!is_valid_address(curAddr)) {
      Serial.printf("Address 0x%x not in valid list\n", curAddr);
      continue;
    }
    
    Serial.print("I2C device found at address 0x");
    if (curAddr < 16) Serial.print("0");
    Serial.print(curAddr, HEX);
    Serial.println(" valid!");

    return curAddr;
  }
  
  Serial.println("No valid I2C devices found");
  return 0;
}

float measureTDS() {
  if(!ADS_TDS.begin(ADDR_TDS)) return 0;

  int16_t val_0 = ADS_TDS.readADC_SingleEnded(0);
  float ADS_volts = ADS_TDS.computeVolts(val_0);
  float compensationFactor = 1.0 + 0.02 * (tdsCompensationTemperature-25.0); 

  Serial.printf("Cuentas ADC = %d , voltaje medido por ADC = %f\n", val_0, ADS_volts);
  float cv = ADS_volts / compensationFactor;

  float tdsValue = 0.5 * (133.42*cv*cv*cv 
                        - 255.86*cv*cv 
                        + 857.39*cv);

  tdsValue = (tdsValue < thresholdppmValue) ? 0 : tdsValue;

  return constrain(tdsValue * tdsCorrectionFactor, minTDSppmValue, maxTDSppmValue);
}
/*
float measureSoilHumidityPercent(){
  if(!ADS_SOIL.begin(ADDR_SOIL)) return 0.0;
  int dry = 17600; // value for dry sensor
  int wet = 5500; // value for wet sensor

  int16_t val_0 = ADS_SOIL.readADC_SingleEnded(0);
  // float voltageFactor = ADS_SOIL.computeVolts(val_0);
  Serial.printf("val = %d\n", val_0);

  int percentageHumididy = map(val_0, wet, dry, 100, 0);

  return constrain(percentageHumididy, 0, 100);
}
*/
float measureRainPercent(){
  if(!ADS_RAIN.begin(ADDR_RAIN)) return -1.0;

  int dry = 14880; // value for dry sensor
  int wet = 17648; // value for wet sensor

  int16_t val_0 = ADS_RAIN.readADC_SingleEnded(0);
  Serial.printf("val = %d\n", val_0);
  // float voltageFactor = ADS_RAIN.computeVolts(val_0);

  int percentageHumididy = map(val_0, dry, wet, 100, 0);  

  return constrain(percentageHumididy, 0, 100);
}

void addMeasurement(const char * state, const char * name, const char * type, int32_t value, const char * unit, bool draw) {
  JsonObject object = dataArray.createNestedObject();
  object["state"] = state;
  object["name"] = name;
  object["type"] = type;
  object["value"] = value;
  object["unit"] = unit;
  object["draw"] = draw;
}

bool probeAddress(uint8_t addr) {
  uint8_t error;
  Wire.beginTransmission(addr);
  error = Wire.endTransmission();

  return error == 0;
}

uint8_t addressFound = 0;

void loop(){
  //-----------Lógica para selección de pantallas-------------
  // uint8_t currentAddress = valid_addresses[(lastAddressIndex + 1) % sizeof(valid_addresses)];
  // Serial.printf("Scanning... I2C bus at address %02x\n", currentAddress);
  // Serial.printf("Scanning... I2C bus at address %02x\n", lastAddress + 1);
  uint8_t addressFound = scanner();
  // if (probeAddress(currentAddress)) addressFound = currentAddress;
  // else
  if (dataArray.size() > 0) {
    Serial.println("Measurements: ");
    serializeJsonPretty(doc, Serial);
    Serial.println();

    // //Envio UDP
    udp.beginPacket(broadcastIP, udpPort);
    serializeJson(doc, udp);
    udp.println();
    udp.endPacket();
      // Serial.println("Broadcast enviado: " + message);
      // Serial.println("Tamaño del mensaje enviado: " + String(message.length()));
    dataArray.clear();
  } 

  Serial.printf("address == %X\n", addressFound);

  switch(addressFound){
    case ADDR_TEMP_HUM:       //TEMPERATURA Y HUMEDAD
    {
      Serial.println("Pantalla Temperatura y humedad");

      //-------Lógica del sensor-------
      uint8_t attempts = 10;
      bool sensorReady = false;
      
      while (attempts-- > 0) {
        delay(100); // Espera entre intentos
        i2c_clear_bus(); // Limpia el bus I2C en caso de error
        
        if (aht.begin()) {
          sensorReady = true;
          break;
        }
        
        Serial.printf("AHT initialization attempt failed (%d remaining)\n", attempts);
        delay(200); // Espera adicional entre reintentos
      }

      if (sensorReady) {
        delay(100); // Pequeña pausa antes de lectura
        
        sensors_event_t humidity, temp;
        aht.getEvent(&humidity, &temp);
  
        Serial.print("Temperature: "); Serial.print(temp.temperature); Serial.println(" degrees C");
        Serial.print("Humidity: "); Serial.print(humidity.relative_humidity); Serial.println("% rH");
  
        addMeasurement("Measuring","AHT", "Temperatura ambiente", temp.temperature          , "°C" , true);
        addMeasurement("Measuring","AHT", "Humedad ambiente"    , humidity.relative_humidity, "%HR", true);
  
        //------Display------
        lv_scr_load(ui_TempHumScreen);
        lv_label_set_text(ui_TempVar, ((String(temp.temperature)+"°C").c_str()));
        lv_label_set_text(ui_HumidityVar, ((String(humidity.relative_humidity)+"%").c_str()));
        lv_arc_set_value(ui_HumidityArc, humidity.relative_humidity);
      } else {
        Serial.println("ERROR: AHT sensor not responding after multiple attempts");
        lv_scr_load(ui_MainScreen);
      }

      break;
    }

    case ADDR_LUX_COLOR:      //LUZ Y COLOR
    {
      Serial.println("Pantalla Luz o Color");
      
      // Limpia el bus I2C antes de inicializar
      i2c_clear_bus();
      delay(100);
      
      if (tsl.begin()) {  //LUZ
        Serial.println(F("Found a TSL2591 sensor"));
        Serial.println("Pantalla Luminosidad");

        //----------Lógica Sensor------------

        uint32_t lum = tsl.getFullLuminosity();
        uint16_t ir, full, lux;
        ir = lum >> 16;
        full = lum & 0xFFFF;
        lux = tsl.calculateLux(full,ir);
        Serial.print(F("Lux: ")); Serial.println(tsl.calculateLux(full, ir), 6);

        addMeasurement("Measuring","TSL2591", "Luminosidad", tsl.calculateLux(full, ir), "lux" , true);

        //---------DISPLAY----------
        lv_scr_load(ui_LuxScreen);
        lv_label_set_text(ui_LuxVar, (String(lux)).c_str());


      } else if (tcs.begin()){    //COLOR
        Serial.println(F("Found a TCS34725 sensor"));

        //-----------LÓGICA SENSOR----------
        uint16_t r, g, b, c, colorTemp, lux;

        tcs.getRawData(&r, &g, &b, &c);
        colorTemp = tcs.calculateColorTemperature(r, g, b);

        int red = map(r, 3299, 18703, 0, 65536);
        int green = map(g, 4519, 23942, 0, 65536);
        int blue = map(b, 3948, 21593, 0, 65536);
        
        red = ((float) r / (float) c ) * (float) 255;
        green = ((float)g / (float)c) * (float) 255;
        blue = ((float)b / (float)c) * (float) 255;

        long hexColor = ((long)red << 16L) | ((long)green << 8L) | (long)blue;

        Serial.print("R: "); Serial.print(red, DEC); Serial.print(" ");
        Serial.print("G: "); Serial.print(green, DEC); Serial.print(" ");
        Serial.print("B: "); Serial.print(blue, DEC); Serial.print(" ");

        Serial.print("Hex color: 0x");
        Serial.println(hexColor, HEX);

        addMeasurement("Measuring","TCS34725", "Color", hexColor, "RGB" , false);
        
        //---------DISPLAY----------
        lv_scr_load(ui_ColorScreen);
        lv_obj_set_style_bg_color(ui_ColorImage, lv_color_hex(hexColor), LV_PART_MAIN | LV_STATE_DEFAULT);

      }

      else{
        Serial.println("ERROR");
        lv_scr_load(ui_MainScreen);
      }

      break;
    }

    case ADDR_RAIN:           //LLUVIA
    {
      Serial.println("Pantalla Lluvia");
      
      // Limpia el bus I2C antes de inicializar
      i2c_clear_bus();
      delay(100);

      //------Lógica Sensor--------
      float rainPercent = measureRainPercent();
      addMeasurement("Measuring","ADS1115", "Lluvia", rainPercent, "%Lluvia", true);

      //-------DISPLAY--------
      lv_scr_load(ui_RainScreen);
      lv_label_set_text(ui_RainVar, (String(rainPercent)+"%").c_str());
      lv_arc_set_value(ui_RainArc, rainPercent);



      break;
    }

    case ADDR_TDS:            //TDS
    {
      Serial.println("Pantalla TDS");
      
      // Limpia el bus I2C antes de inicializar
      i2c_clear_bus();
      delay(100);

      //------Lógica Sensor--------
      int tds_value = (int)measureTDS();

      addMeasurement("Measuring","ADS1115", "Material particulado", tds_value, "ppm", true);


      lv_label_set_text(ui_TdsVar, (String(tds_value)+" ppm").c_str());
      //-------DISPLAY--------
      lv_scr_load(ui_TdsScreen);

      delay(1000);


      break;
    }
/*
    case ADDR_SOIL:           //HUMEDAD DE SUELO
    {
      Serial.println("Pantalla Humedad de suelo");

      //------Lógica Sensor--------
      float soilHumPercent = measureSoilHumidityPercent();
      addMeasurement("Measuring","ADS1115", "Humedad suelo", soilHumPercent, "%H", true);

      //-------DISPLAY--------
      lv_scr_load(ui_SoilScreen);
      lv_label_set_text(ui_SoilVar, (String(soilHumPercent)+"%").c_str());
      lv_arc_set_value(ui_SoilArc, soilHumPercent);
      
   /*   String sensor = String(soilHumPercent);
      String mensaje = sensor;
      udp.beginPacket(broadcastIP, udpPort);
      udp.print(mensaje);
      udp.endPacket();

      delay(1000);

      break;
    }
*/
    case ADDR_SEESAW:           //HUMEDAD DE SUELO
    {
      Serial.println("Pantalla Humedad de suelo");
      
      // Limpia el bus I2C antes de inicializar
      i2c_clear_bus();
      delay(100);
      
      //------Lógica Sensor--------
      if (!ss.begin(0x36)) {
      Serial.println("ERROR! seesaw not found");
      while(1) delay(1);
      } else {
        Serial.println(ss.getVersion(), HEX);
      }
      float tempC = ss.getTemp();
      uint16_t capread = ss.touchRead(0);
      if (capread>=600)capread=600;
      int wet = 600;
      int dry = 316;
      int percentageHumididy = map(capread, wet, dry, 100, 0);
      addMeasurement("Measuring","ADS1115", "Humedad suelo", percentageHumididy, "%H", true);

      //-------DISPLAY--------
      lv_scr_load(ui_TempHumScreen);
      lv_label_set_text(ui_TempVar, ((String(tempC)+"°C").c_str()));
      lv_label_set_text(ui_HumidityVar, ((String(percentageHumididy)+"%").c_str()));
      lv_arc_set_value(ui_HumidityArc, percentageHumididy);
      
   /*   String sensor = String(soilHumPercent);
      String mensaje = sensor;
      udp.beginPacket(broadcastIP, udpPort);
      udp.print(mensaje);
      udp.endPacket();
*/
      delay(1000);

      break;
    }

    case ADDR_PRESS:       //PRESIÓN Y ALTITUD
    {
      Serial.println("Pantalla Presión");
      
      // Limpia el bus I2C antes de inicializar
      i2c_clear_bus();
      delay(100);

      //-------Lógica del sensor-------
      if (!bmp.begin(0x76)) {
        Serial.println("Error with bmp sensor");
        while (1) delay(10);
      } 

      bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                  Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                  Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                  Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                  Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */

      Serial.print("Pressure: "); Serial.print(bmp.readPressure()); Serial.println("Pa");
      Serial.print("Approx altitude: "); Serial.print(bmp.readAltitude(1013.25)); Serial.println("m");

      addMeasurement("Measuring","BMP", "Presion", bmp.readPressure()         , "Pa" , true);
      addMeasurement("Measuring","BMP", "Altitud"    , bmp.readAltitude(1013.25), "m", true);

      //------Display------
      lv_scr_load(ui_PressAltScreen);
      lv_label_set_text(ui_PressVar, ((String(bmp.readPressure() )+"Pa").c_str()));
      lv_label_set_text(ui_AltVar, ((String(bmp.readAltitude(1013.25))+"m").c_str()));

      break;
    }

    default:                  //MAIN SCREEN
    {
      if (lastAddress == 0 && addressFound == 0) {
        addMeasurement("OK","NO", "NO"    , 0, "NO", true);
        Serial.println("No corresponde a ningún sensor ingresado");
        Serial.println("Pantalla principal");
        uint16_t analogVolts = analogReadMilliVolts(BAT_PIN);
        float voltage = analogVolts * 3.0 / 1000;
        float maxVoltage = 4.2; // Voltaje máximo de la batería
        float minVoltage = 3.0; // Voltaje mínimo de la batería
        float firstThreshold = 3.0 + (maxVoltage - minVoltage) / 3; // Primer umbral de advertencia
        float secondThreshold = 3.0 + 2 * (maxVoltage - minVoltage) / 3; // Segundo umbral de advertencia

        lv_label_set_text(ui_BatteryText, ((String((voltage - minVoltage) / (maxVoltage - minVoltage) * 100) + "%").c_str()));
        
        if (voltage < firstThreshold) {
            // Acción para el primer umbral
            lv_obj_set_style_bg_color(ui_BatteryBar1, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar2, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar3, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);

        } else if (voltage < secondThreshold) {
            // Acción para el segundo umbral
            lv_obj_set_style_bg_color(ui_BatteryBar1, lv_color_hex(0xFFFF00), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar2, lv_color_hex(0xFFFF00), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar3, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
        } else {
            // Acción para el tercer umbral
            lv_obj_set_style_bg_color(ui_BatteryBar1, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar2, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(ui_BatteryBar3, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
        }

        lv_scr_load(ui_MainScreen);
      }
      break;
    }
  }



  Serial.println();
  Timer_Loop();
  lastAddress = addressFound;
  lastAddressIndex++;
  delay(500);
}
