//настройки

#define use_touchscreen 1       //использовать или нет тачскрин
#define SerialSpeed     115200  //скорость Serial монитора
#define logEverySeconds 30      //каждые N секунд сохранять лог в файл

//распиновка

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
int timing_log=0; //счетчик секунд для сохранения лога в файл
//мин макс между логгированием
float ADCmin=0;
float ADCmax=0;

//bluetooth includes:
#include "NimBLEDevice.h"
#include "bluetooth_funct.h"
//uint8_t latestMessageID[4]={0,0,0,0};//old

//file system library
#include <LittleFS.h>
using fs::File;

bool file_listing_mode=false;

// put function declarations here:
#include "functions.h" //всякие функции
#include "rtc_init.h" //rtc init
#include "bluetooth_init.h"   // блютус инит
#include "adc_init.h"         // АЦП инит
#include "filesystem_init.h"  // инициализация файловой системы

void setup()
{  
  //serial init////////////////////////////////
  Serial.begin(SerialSpeed); delay(1000); Serial.println("Program started...");
  
  //RGB LED indication: neopixelWrite(RGB_PIN, 0, 64, 0); //rgbLedWrite(48/*38*/, 0, 64, 0);//адресный RGB светодиод - зажечь зеленый на 25%
  //delay(1000);

#ifdef use_touchscreen //для отладки на тачскрине
  touchscreen_init(); //инит экрана и вывод тестовой надписи
#endif  
    
    init_RTC();
    init_BLE();
    init_ADC();
    init_FS();
    
    uniprint("Дата          Время Мин>Текущ<Макс :лог");
    
    timing    =millis();              //таймер инит //tft.drawString((String)"End setup(). Current millis="+timing, 5, printY+=h);//сколько времени занял setup() и заодно проверка работает ли millis()
    timing_log=millis();

}//end setup()

//////////////////////////////////////////////////////////loop()///////////////////////////////////////////////////

void loop()
  {
  //раз в секунду опрашиваем АЦП и RTC, обновляем мин и макс значения. выводим на экран время до обновления лога. все в фоормате
  //дата/время/мин/макс/время до обновления лога.
  if(millis()-timing>1000 && !file_listing_mode) { timing=millis();
                              //read RTC
                              RtcDateTime now = Rtc.GetDateTime();
                              String current_time_str=(String)now.Day() + "." + (String)now.Month() + "." + (String)now.Year() + " " + (String)now.Hour() + ":" + (String)now.Minute() + ":" + (String)now.Second();
                              //Serial.printf("%02u.%02u.%04u %02u:%02u:%02u\n", now.Day(), now.Month(), now.Year(), now.Hour(), now.Minute(), now.Second());

                              // Read ADC conversion result
                              //int16_t result; // Alternatively, read the conversion result and convert it to voltage - float voltage; status = adc.readConversionVoltage(voltage);
                              float ADCresult; status = adc.readConversionVoltage(ADCresult);//readConversion(result);
                              //update min/max
                              if(ADCresult>ADCmax) ADCmax=ADCresult;
                              if(ADCresult<ADCmin || ADCmin==0) ADCmin=ADCresult;

                              if (status != Status::Ok) { printADCerror(status); } // Handle the error - Print the error
                              else                      { uniprint((String) current_time_str+": "+ADCmin+">"+ADCresult+"<"+ADCmax+" :"+(logEverySeconds-( (millis()-timing_log)/1000))+"          " ,1);}// не сдвигать на следующую строку

                              //если таймер истек то логгируем и обновляем таймер логгирования
                              if(millis()-timing_log>(logEverySeconds*1000) ) { timing_log=millis();//обновляем таймер логгирования
                                                                                save_log_now(); }
                            }//end if timing

    // Если в Serial монитор ввели текст — отправляем его по BLE на телефон
    if (deviceConnected && Serial.available()) { String input = Serial.readStringUntil('\n');
                                                  input.trim(); // Убираем лишние символы переноса строки
                                                  if (input.length() > 0) {  uniprint((String)"Serial -> BLE: "+input);
                                                                              String payload = input + "\n"; // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                                                                              pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length()); pTxCharacteristic->notify();
                                                                          }//конец если пришло непусто
                                                }//end if в сериал что-то пришло

    delay(10); //заглушка для задержки чтобы передать управление другим задачам, например BLE

}//end loop()