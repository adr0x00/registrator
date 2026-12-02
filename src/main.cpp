//main settings:
#define use_touchscreen 1 //использовать или нет тачскрин

#include <Arduino.h>

#ifdef use_touchscreen
  #include "touchscreen.h"
#endif

//bluetooth includes:
#include "NimBLEDevice.h"
#include "bluetooth_funct.h"
uint8_t latestMessageID[4]={0,0,0,0};//old

// put function declarations here:
int myFunction(int, int);

void setup() {
  // put your setup code here, to run once:
  int funct_result = myFunction(2, 3);

  funct_result=funct_result;//use it

  //serial init////////////////////////////////
  Serial.begin(115200);
  //delay(1000);
  //Serial.println(PROGRAM_VERSION);

  //RGB LED indication/////////////////////////
  //neopixelWrite(RGB_PIN, 0, 0, 64); //rgbLedWrite(48/*38*/, 0, 64, 0);//адресный RGB светодиод - зажечь зеленый на 25%
  //delay(1000);

#ifdef use_touchscreen
  touchscreen_init(); //инит экрана и вывод тестовой надписи
#endif  

    //Serial.begin(115200);

    //блютус инит
    #include "bluetooth_init.h"

}

void loop() {
  // put your main code here, to run repeatedly:
    // Если в Serial монитор ввели текст — отправляем его по BLE на телефон
    if (deviceConnected && Serial.available()) {
        String input = Serial.readStringUntil('\n');
        input.trim(); // Убираем лишние символы переноса строки
        
        if (input.length() > 0) {
            // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
            String payload = input + "\n"; 
            pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length());
            pTxCharacteristic->notify();
            
            Serial.print("Serial -> BLE: ");
            Serial.println(input);
        }
    }
    delay(10);

//обработка тача
  if (touchscreen.touched()) { // Checks if Touchscreen was touched, and prints X, Y and Pressure (Z) info on the TFT display and Serial Monitor
    TS_Point p = touchscreen.getPoint(); // Get Touchscreen points
    // Calibrate Touchscreen points with map function to the correct width and height // see my calibration sketch to get the data 'Esp32_CYD_Tft_Ili9341_TouchCalibration_v02'
    x = map(p.x, 460, 3650, 1, SCREEN_WIDTH);
    y = map(p.y, 380, 3818, 1, SCREEN_HEIGHT);
    z = p.z;

    if ((x > FRAME_X) && (x < (FRAME_X + FRAME_W))) {
      if ((y > FRAME_Y) && (y < (FRAME_Y + FRAME_H))) { //отправить по блютус
                                                        String msg = "test text from ESP";
                                                        pTxCharacteristic->setValue(msg.c_str());
                                                        pTxCharacteristic->notify();
                                                        delay(500); // debounce 'button'
                                                      }
                                                    }
  }
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}