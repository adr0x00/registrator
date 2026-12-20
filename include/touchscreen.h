// TFT Display
  #include <TFT_eSPI.h>     // Hardware-specific library
  TFT_eSPI tft = TFT_eSPI();  // Invoke custom library with default width and height
  
  //#include <XPT2046_Touchscreen.h> // XPT2046_Touchscreen library
  // // #define XPT2046_IRQ  -1 // T_IRQ // Touchscreen pins
  //#define XPT2046_MOSI 2   // T_DIN
  //#define XPT2046_MISO 41  // T_OUT
  //#define XPT2046_CLK 42   // T_CLK
  //#define XPT2046_CS 1     // T_CS
  //SPIClass touchscreenSPI = SPIClass(VSPI);//SPIClass touchscreenSPI = SPIClass(HSPI);
  //XPT2046_Touchscreen touchscreen(XPT2046_CS);
  #define DISPLAY_PORTRAIT_MODE 0//2
  #define SCREEN_WIDTH 240
  #define SCREEN_HEIGHT 320
  //int x, y, z; // Touchscreen coordinates: (x, y) and pressure (z)
  //#define FRAME_X 143 // Button position and size 
  //#define FRAME_Y 266
  //#define FRAME_W 100//size
  //#define FRAME_H 50

  extern int printY=20;
  extern int h=11;//высота строки для след строки

  void touchscreen_init()
    {
        //инит экрана и вывод тестовой надписи
        //touchscreenSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS); // Start the SPI for the touchscreen and init the touchscreen
        //touchscreen.begin(touchscreenSPI);
        //touchscreen.setRotation(DISPLAY_PORTRAIT_MODE);// Set the Touchscreen rotation in portrait mode

        #ifdef use_touchscreen
        tft.begin(); tft.setRotation(DISPLAY_PORTRAIT_MODE); tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_GREEN); tft.drawCentreString("Events log:", 120, 0, 2);
        tft.setTextSize(1); tft.setTextColor(TFT_GREEN, TFT_BLACK);
        #endif

        //tft.fillRect(FRAME_X, FRAME_Y, FRAME_W, FRAME_H, TFT_GREEN); tft.setTextSize(2); tft.setTextColor(TFT_BLACK);
        //tft.drawString("Send msg", FRAME_X+ 2, 291);
    }

void uniprint(String str, int DoNotShift=0) // Print string to serial and display
    {
        if(use_touchscreen) {
                              #ifdef use_touchscreen
                              tft.drawString(str, 5, printY+=h);
                              if(DoNotShift==1) printY-=h;
                              #endif
                            }
        //else
                        Serial.println(str);

        //если экран ЕСТЬ переполнился по вертикали
        if(printY>300 && use_touchscreen) {  printY=20;
                                      #ifdef use_touchscreen
                                      tft.fillScreen(TFT_BLACK);
                                      tft.setTextColor(TFT_GREEN); tft.drawCentreString("Events log:", 120, 0, 2);
                                      tft.setTextSize(1); tft.setTextColor(TFT_GREEN, TFT_BLACK);
                                      #endif
                                    }
    }
