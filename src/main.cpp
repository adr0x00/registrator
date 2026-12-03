//настройки

#define use_touchscreen 1 //использовать или нет тачскрин
#define SerialSpeed 115200 //скорость Serial монитора

//разводка

#define RTC_PIN_DAT 5
#define RTC_PIN_CLK 4
#define RTC_PIN_RST 6

//includes////////////////////////////////////////////////////////////////////////////////

#include <Arduino.h>

//сначал инитим тачскрин чтобы потом выводить на него ошибки и уведомления

//#ifdef use_touchscreen
  #include "touchscreen.h"
//#endif

//RTC
#include <ThreeWire.h>
#include <RtcDS1302.h>
ThreeWire myWire(RTC_PIN_DAT, RTC_PIN_CLK, RTC_PIN_RST);// DAT, CLK, RST
RtcDS1302<ThreeWire> Rtc(myWire);

//ADC library
#include "ADS1115.h"
using namespace ADS1115;
ADS1115_ADC adc(I2CAddress::Gnd);// Using default Wire object
//TwoWire myWire(1); ADS1115_ADC adc1(I2CAddress::Gnd, myWire);// Using a custom Wire object - если например 2 устройства висят, например RTC
Status status; // переменная для хранения статуса работы ADC
int timing=0; //счетчик секунд для опроса ADC

//bluetooth includes:
#include "NimBLEDevice.h"
#include "bluetooth_funct.h"
//uint8_t latestMessageID[4]={0,0,0,0};//old

// put function declarations here:
#include "functions.h" //всякие функции

void setup()
{  
  //serial init////////////////////////////////
  Serial.begin(SerialSpeed); //delay(1000); Serial.println(PROGRAM_VERSION);

  #include "rtc_init.h" //rtc init
  
  //RGB LED indication/////////////////////////
  //neopixelWrite(RGB_PIN, 0, 0, 64); //rgbLedWrite(48/*38*/, 0, 64, 0);//адресный RGB светодиод - зажечь зеленый на 25%
  //delay(1000);

#ifdef use_touchscreen
  touchscreen_init(); //инит экрана и вывод тестовой надписи
#endif  

    #include "bluetooth_init.h" //блютус инит
    #include "adc_init.h"       //АЦП инит

    timing=millis();            //таймер инит //tft.drawString((String)"End setup(). Current millis="+timing, 5, printY+=h);//сколько времени занял setup() и заодно проверка работает ли millis()

}//end setup()

//////////////////////////////////////////////////////////loop()///////////////////////////////////////////////////

void loop() {

  //раз в секунду опрашиваем АЦП и RTC, выводим на экран
  if(millis()-timing>1000) { timing=millis();
                              //read RTC
                              RtcDateTime now = Rtc.GetDateTime();
                              String current_time_str=(String)now.Day() + "." + (String)now.Month() + "." + (String)now.Year() + " " + (String)now.Hour() + ":" + (String)now.Minute() + ":" + (String)now.Second();
                              //Serial.printf("%02u.%02u.%04u %02u:%02u:%02u\n", now.Day(), now.Month(), now.Year(), now.Hour(), now.Minute(), now.Second());

                              // Read ADC conversion result
                              //int16_t result; // Alternatively, read the conversion result and convert it to voltage - float voltage; status = adc.readConversionVoltage(voltage);
                              float result; status = adc.readConversionVoltage(result);//readConversion(result);
                              if (status != Status::Ok) { printADCerror(status); } // Handle the error
                              else                      { uniprint((String) current_time_str+": "+result); }// Print the error      

                            }//end if timing

    // Если в Serial монитор ввели текст — отправляем его по BLE на телефон
    if (deviceConnected && Serial.available()) { String input = Serial.readStringUntil('\n');
                                                  input.trim(); // Убираем лишние символы переноса строки
        
                                                  if (input.length() > 0) { // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                                                                            String payload = input + "\n"; 
                                                                            pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length());
                                                                            pTxCharacteristic->notify();
                                                                            uniprint((String)"Serial -> BLE: "+input);
                                                                          }
                                                }//end if в сериал что-то пришло

    delay(10); //залушка для задержки чтобы передать управление другим задачам, например BLE

  //если экран ЕСТЬ переполнился по вертикали
  if(printY>300 && use_touchscreen) {  printY=20;
                                      #ifdef use_touchscreen
                                      tft.fillScreen(TFT_BLACK);
                                      tft.setTextColor(TFT_GREEN); tft.drawCentreString("Events log:", 120, 0, 2);
                                      tft.setTextSize(1); tft.setTextColor(TFT_GREEN, TFT_BLACK);
                                      #endif
                                    }

}//end loop()