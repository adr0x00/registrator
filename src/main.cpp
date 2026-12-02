#define use_touchscreen 1 //использовать или нет тачскрин

#ifdef use_touchscreen
  #include "touchscreen.h"
#endif

// put function declarations here:
int myFunction(int, int);

void setup() {
  // put your setup code here, to run once:
  int funct_result = myFunction(2, 3);

  funct_result=funct_result;//use it

  //serial init////////////////////////////////
  //Serial.begin(115200);
  //delay(1000);
  //Serial.println(PROGRAM_VERSION);

  //RGB LED indication/////////////////////////
  //neopixelWrite(RGB_PIN, 0, 0, 64); //rgbLedWrite(48/*38*/, 0, 64, 0);//адресный RGB светодиод - зажечь зеленый на 25%
  //delay(1000);

#ifdef use_touchscreen
  touchscreen_init(); //инит экрана и вывод тестовой надписи
#endif  
}

void loop() {
  // put your main code here, to run repeatedly:
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}