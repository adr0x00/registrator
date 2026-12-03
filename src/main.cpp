//main settings:
#define use_touchscreen 1 //использовать или нет тачскрин

//includes:

#include <Arduino.h>
#include "ADS1115.h"//ADC library
using namespace ADS1115;
ADS1115_ADC adc(I2CAddress::Gnd);// Using default Wire object
//TwoWire myWire(1); ADS1115_ADC adc1(I2CAddress::Gnd, myWire);// Using a custom Wire object - если например 2 устройства висят, например RTC
int timing=0; //счетчик секунд для опроса ADC
Status status; // переменная для хранения статуса работы ADC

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
  //int funct_result = myFunction(2, 3);
  //funct_result=funct_result;//use it

  //serial init////////////////////////////////
  Serial.begin(115200); //delay(1000); Serial.println(PROGRAM_VERSION);

  //RGB LED indication/////////////////////////
  //neopixelWrite(RGB_PIN, 0, 0, 64); //rgbLedWrite(48/*38*/, 0, 64, 0);//адресный RGB светодиод - зажечь зеленый на 25%
  //delay(1000);

#ifdef use_touchscreen
  touchscreen_init(); //инит экрана и вывод тестовой надписи
#endif  

    //блютус инит
    #include "bluetooth_init.h"



    //инит ADC
    Wire.begin(42, 41); // SDA = 42, SCL = 41// Initialize I2C communication
    if (!adc.isConnected())   { tft.drawString( (String) "ADC connect error",     5, printY+=h); } // Check if the ADC is connected
    else                      { tft.drawString( (String) "ADC connected",         5, printY+=h); }
    status = adc.init();// Initialize the ADC
    if (status != Status::Ok) {       if(status==Status::DataTooLong)             tft.drawString("ADC init err: DataTooLong",             5, printY+=h); // Handle the error // Print the error
                                else  if(status==Status::ReceivedNackOnTxAddress) tft.drawString("ADC init err: ReceivedNackOnTxAddress", 5, printY+=h);
                                else  if(status==Status::ReceivedNackOnTxData)    tft.drawString("ADC init err: ReceivedNackOnTxData",    5, printY+=h);
                                else  if(status==Status::OtherError)              tft.drawString("ADC init err: OtherError",              5, printY+=h);
                                else  if(status==Status::Timeout)                 tft.drawString("ADC init err: Timeout",                 5, printY+=h);
                                else  if(status==Status::FailedToRequestBytes)    tft.drawString("ADC init err: FailedToRequestBytes",    5, printY+=h);
                                else  if(status==Status::ChannelOutOfRange)       tft.drawString("ADC init err: ChannelOutOfRange",       5, printY+=h); }
    else                      { tft.drawString( (String) "ADC initialized",       5, printY+=h); }// Print the error      
  
    // Start a single-shot conversion using the current Mux configuration
    Status status = adc.startContinuousConversion(3);//вход 3 //startSingleShotConversion();
    if (status != Status::Ok) {       if(status==Status::DataTooLong)             tft.drawString("Start conversation err: DataTooLong",             5, printY+=h); // Handle the error // Print the error
                                else  if(status==Status::ReceivedNackOnTxAddress) tft.drawString("Start conversation err: ReceivedNackOnTxAddress", 5, printY+=h);
                                else  if(status==Status::ReceivedNackOnTxData)    tft.drawString("Start conversation err: ReceivedNackOnTxData",    5, printY+=h);
                                else  if(status==Status::OtherError)              tft.drawString("Start conversation err: OtherError",              5, printY+=h);
                                else  if(status==Status::Timeout)                 tft.drawString("Start conversation err: Timeout",                 5, printY+=h);
                                else  if(status==Status::FailedToRequestBytes)    tft.drawString("Start conversation err: FailedToRequestBytes",    5, printY+=h);
                                else  if(status==Status::ChannelOutOfRange)       tft.drawString("Start conversation err: ChannelOutOfRange",       5, printY+=h); }
    else                      { tft.drawString( (String) "Conversation started",       5, printY+=h); }// Print the error      

    timing=millis();

    tft.drawString((String)"End setup(). Current millis="+timing, 5, printY+=h);
    
}//end setup()



void loop() {

  if(millis()-timing>1000) { timing=millis();
                              // Read the conversion result
                              int16_t result; // Alternatively, read the conversion result and convert it to voltage - float voltage; status = adc.readConversionVoltage(voltage);
                              //tft.drawString("Start reading ADC", 5, printY+=h);
                              status = adc.readConversion(result);
                              //tft.drawString("End reading ADC", 5, printY+=h);
                                      // Handle the error
  if (status != Status::Ok) {         if(status==Status::DataTooLong)             tft.drawString("Start conversation err: DataTooLong",             5, printY+=h); // Handle the error // Print the error
                                else  if(status==Status::ReceivedNackOnTxAddress) tft.drawString("Start conversation err: ReceivedNackOnTxAddress", 5, printY+=h);
                                else  if(status==Status::ReceivedNackOnTxData)    tft.drawString("Start conversation err: ReceivedNackOnTxData",    5, printY+=h);
                                else  if(status==Status::OtherError)              tft.drawString("Start conversation err: OtherError",              5, printY+=h);
                                else  if(status==Status::Timeout)                 tft.drawString("Start conversation err: Timeout",                 5, printY+=h);
                                else  if(status==Status::FailedToRequestBytes)    tft.drawString("Start conversation err: FailedToRequestBytes",    5, printY+=h);
                                else  if(status==Status::ChannelOutOfRange)       tft.drawString("Start conversation err: ChannelOutOfRange",       5, printY+=h); }
    else                      { tft.drawString( (String) "ADC result: "+result,       5, printY+=h); }// Print the error      
                            }//end if timing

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
/*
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
  }//end if screen touched.
  */
  //delay(100);
  if(printY>300)printY=20;
}//end loop()

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}