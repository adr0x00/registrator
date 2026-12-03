//main settings:
#define use_touchscreen 1 //использовать или нет тачскрин

//includes:

#include <Arduino.h>

//RTC
#include <ThreeWire.h>
#include <RtcDS1302.h>
ThreeWire myWire(5, 4, 6);// DAT, CLK, RST
RtcDS1302<ThreeWire> Rtc(myWire);

#ifdef use_touchscreen
  #include "touchscreen.h"
#endif

#include "ADS1115.h"//ADC library
using namespace ADS1115;
ADS1115_ADC adc(I2CAddress::Gnd);// Using default Wire object
//TwoWire myWire(1); ADS1115_ADC adc1(I2CAddress::Gnd, myWire);// Using a custom Wire object - если например 2 устройства висят, например RTC
int timing=0; //счетчик секунд для опроса ADC
Status status; // переменная для хранения статуса работы ADC

void printADCerror(Status status) // Handle the error // Print the error
  {
                                      if(status==Status::DataTooLong)             tft.drawString("Start conversation err: DataTooLong",             5, printY+=h); 
                                else  if(status==Status::ReceivedNackOnTxAddress) tft.drawString("Start conversation err: ReceivedNackOnTxAddress", 5, printY+=h);
                                else  if(status==Status::ReceivedNackOnTxData)    tft.drawString("Start conversation err: ReceivedNackOnTxData",    5, printY+=h);
                                else  if(status==Status::OtherError)              tft.drawString("Start conversation err: OtherError",              5, printY+=h);
                                else  if(status==Status::Timeout)                 tft.drawString("Start conversation err: Timeout",                 5, printY+=h);
                                else  if(status==Status::FailedToRequestBytes)    tft.drawString("Start conversation err: FailedToRequestBytes",    5, printY+=h);
                                else  if(status==Status::ChannelOutOfRange)       tft.drawString("Start conversation err: ChannelOutOfRange",       5, printY+=h); 
  }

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

  Rtc.Begin(); if (!Rtc.GetIsRunning()) { Rtc.SetIsRunning(true);
                                          RtcDateTime compiled = RtcDateTime(__DATE__, __TIME__);
                                          Rtc.SetDateTime(compiled); }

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
    if (status != Status::Ok) { printADCerror(status); }
    else                      { tft.drawString( (String) "ADC initialized",       5, printY+=h); }// Print the error      
  
    // Start a single-shot conversion using the current Mux configuration
    Status status = adc.startContinuousConversion(3);//вход 3 //startSingleShotConversion();
    if (status != Status::Ok) { printADCerror(status); }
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
                              if (status != Status::Ok) {   printADCerror(status); }
                                else                      { tft.drawString( (String) "ADC result: "+result,       5, printY+=h); }// Print the error      

                              RtcDateTime now = Rtc.GetDateTime();

                              String str=(String)now.Day() + "." + (String)now.Month() + "." + (String)now.Year() + " " +
                                          (String)now.Hour() + ":" + (String)now.Minute() + ":" + (String)now.Second();
                              tft.drawString(str, 5, printY+=h);
                              //Serial.printf("%02u.%02u.%04u %02u:%02u:%02u\n", now.Day(), now.Month(), now.Year(), now.Hour(), now.Minute(), now.Second());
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

  //delay(100);
  if(printY>300) {  printY=20; tft.fillScreen(TFT_BLACK);
                    tft.setTextColor(TFT_GREEN); tft.drawCentreString("Events log:", 120, 0, 2);
                    tft.setTextSize(1); tft.setTextColor(TFT_GREEN, TFT_BLACK); }
}//end loop()