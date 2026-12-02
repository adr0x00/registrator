//main settings:
#define use_touchscreen 1 //использовать или нет тачскрин

#include <Arduino.h>

#ifdef use_touchscreen
  #include "touchscreen.h"
#endif

//bluetooth includes:
#include "NimBLEDevice.h"
#include "bluetooth_funct.h"
uint8_t latestMessageID[4]={0,0,0,0};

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

  
  if (pClient != nullptr && pClient->isConnected()) {
        auto pAncsService = pClient->getService(ancsServiceUUID);
        if (pAncsService == nullptr) {  Serial.printf("Failed to find our service UUID: %s\n", ancsServiceUUID.toString().c_str()); return; }
        // Obtain a reference to the characteristic in the service of the remote BLE server.
        auto pNotificationSourceCharacteristic = pAncsService->getCharacteristic(notificationSourceCharacteristicUUID);
        if (pNotificationSourceCharacteristic == nullptr) { Serial.printf("Failed to find our characteristic UUID: %s\n", notificationSourceCharacteristicUUID.toString().c_str()); return; }
        // Obtain a reference to the characteristic in the service of the remote BLE server.
        auto pControlPointCharacteristic = pAncsService->getCharacteristic(controlPointCharacteristicUUID);
        if (pControlPointCharacteristic == nullptr) { Serial.printf("Failed to find our characteristic UUID: %s\n", controlPointCharacteristicUUID.toString().c_str()); return; }
        // Obtain a reference to the characteristic in the service of the remote BLE server.
        auto pDataSourceCharacteristic = pAncsService->getCharacteristic(dataSourceCharacteristicUUID);
        if (pDataSourceCharacteristic == nullptr) { Serial.printf("Failed to find our characteristic UUID: %s\n", dataSourceCharacteristicUUID.toString().c_str()); return; }
        pDataSourceCharacteristic->subscribe(true, dataSourceNotifyCallback);
        pNotificationSourceCharacteristic->subscribe(true, NotificationSourceNotifyCallback);

        while (1) {
            if (pendingNotification || incomingCall) {
                // CommandID: CommandIDGetNotificationAttributes
                // 32bit uid
                // AttributeID
                Serial.println("Requesting details...");
                uint8_t val[8] =
                    {0x0, latestMessageID[0], latestMessageID[1], latestMessageID[2], latestMessageID[3], 0x0, 0x0, 0x10};
                pControlPointCharacteristic->writeValue(val, 6, true); // Identifier
                val[5] = 0x1;
                pControlPointCharacteristic->writeValue(val, 8, true); // Title
                val[5] = 0x3;
                pControlPointCharacteristic->writeValue(val, 8, true); // Message
                val[5] = 0x5;
                pControlPointCharacteristic->writeValue(val, 6, true); // Date

                while (incomingCall) { if (Serial.available() > 0) { acceptCall = Serial.read(); Serial.println((char)acceptCall); }

                    if (acceptCall == 49) { // call accepted , get number 1 from serial
                        const uint8_t vResponse[] =
                            {0x02, latestMessageID[0], latestMessageID[1], latestMessageID[2], latestMessageID[3], 0x00};
                        pControlPointCharacteristic->writeValue((uint8_t*)vResponse, 6, true);

                        acceptCall = 0;
                        // incomingCall = false;
                    } else if (acceptCall == 48) { // call rejected , get number 0 from serial
                        const uint8_t vResponse[] =
                            {0x02, latestMessageID[0], latestMessageID[1], latestMessageID[2], latestMessageID[3], 0x01};
                        pControlPointCharacteristic->writeValue((uint8_t*)vResponse, 6, true);

                        acceptCall   = 0;
                        incomingCall = false;
                    }
                }

                pendingNotification = false;
            }
            delay(1);
        }
    }
    delay(1);
    
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}