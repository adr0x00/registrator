#include <Arduino.h>
#include "NimBLEDevice.h"


// Стандартные UUID для Nordic UART Service (удобно для терминалов на Android)
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E" // Телефон -> ESP32
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E" // ESP32 -> Телефон

NimBLEServer* pServer = nullptr;
NimBLECharacteristic* pTxCharacteristic = nullptr;
bool deviceConnected = false;

// Колбэки подключения и отключения
class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
        deviceConnected = true;
        tft.drawString("BLE: Устройство подключено",5, printY+=h);
        
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
        deviceConnected = false;
        tft.drawString("BLE: Устройство отключено",5, printY+=h);
    }
};

// Колбэк приема данных от телефона
class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
        std::string rxValue = pCharacteristic->getValue();
        if (rxValue.length() > 0) {
            tft.drawString( (String) "BLE -> Serial: " + rxValue.c_str(), 5, printY+=h);
            
        }
    }
};


/*


extern NimBLEUUID ancsServiceUUID("7905F431-B5CE-4E99-A40F-4B1E122D00D0");
extern NimBLEUUID notificationSourceCharacteristicUUID("9FBF120D-6301-42D9-8C58-25E699A21DBD");
extern NimBLEUUID controlPointCharacteristicUUID("69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9");
extern NimBLEUUID dataSourceCharacteristicUUID("22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB");

extern uint8_t latestMessageID[4];
extern boolean pendingNotification   = false;
extern boolean incomingCall          = false;
extern uint8_t acceptCall            = 0;

NimBLEClient* pClient;

//старое для вывода системных уведомлений подключенного телефона:

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) {
        Serial.printf("Client connected: %s\n", connInfo.getAddress().toString().c_str());
        pClient = pServer->getClient(connInfo);
        tft.drawString("Client connected!", 5, printY+=h);
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) {
        tft.drawString((String)"Client disconnected: "+connInfo.getAddress(), 5, printY+=h);
        tft.drawString((String)"reason: "+reason, 5, printY+=h);
    }
} serverCallbacks;

void dataSourceNotifyCallback(NimBLERemoteCharacteristic* pDataSourceCharacteristic,
                                     uint8_t*                    pData,
                                     size_t                      length,
                                     bool                        isNotify) {
    // Serial.print("Notify callback for characteristic ");
    // Serial.print(pDataSourceCharacteristic->getUUID().toString().c_str());
    // Serial.print(" of data length ");
    // Serial.println(length);
    for (int i = 0; i < length; i++) { if (i > 7) { Serial.write(pData[i]); }
                                        else { Serial.print(pData[i], HEX);
                                                Serial.print(" "); } }
    Serial.println();
}

void NotificationSourceNotifyCallback(NimBLERemoteCharacteristic* pNotificationSourceCharacteristic,
                                             uint8_t*                    pData,
                                             size_t                      length,
                                             bool                        isNotify) {

    if(printY>300)printY=20;

    if (pData[0] == 0) {
        Serial.println("New notification!");
        latestMessageID[0] = pData[4];
        latestMessageID[1] = pData[5];
        latestMessageID[2] = pData[6];
        latestMessageID[3] = pData[7];

        switch (pData[2]) {
            case 0: tft.drawString("Category: Other", 5, printY+=h); break;
            case 1: incomingCall = true; tft.drawString("Category: Incoming call", 5, printY+=h); break;
            case 2: tft.drawString("Category: Missed call", 5, printY+=h); break;
            case 3: tft.drawString("Category: Voicemail", 5, printY+=h); break;
            case 4: tft.drawString("Category: Social", 5, printY+=h); break;
            case 5: tft.drawString("Category: Schedule", 5, printY+=h); break;
            case 6: tft.drawString("Category: Email", 5, printY+=h); break;
            case 7: tft.drawString("Category: News", 5, printY+=h); break;
            case 8: tft.drawString("Category: Health", 5, printY+=h); break;
            case 9: tft.drawString("Category: Business", 5, printY+=h); break;
            case 10: tft.drawString("Category: Location", 5, printY+=h); break;
            case 11: tft.drawString("Category: Entertainment", 5, printY+=h); break;
            default: break;
        }
    } else if (pData[0] == 1) { tft.drawString("Notification Modified!", 5, printY+=h);
                                if (pData[2] == 1) { tft.drawString("Call Changed!", 5, printY+=h); }
    } else if (pData[0] == 2) { tft.drawString("Notification Removed!", 5, printY+=h);
                                if (pData[2] == 1) { tft.drawString("Call Gone!", 5, printY+=h); }
    }
    pendingNotification = true;
}

*/

