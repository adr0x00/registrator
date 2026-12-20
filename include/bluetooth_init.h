/*
    NimBLEDevice::init("Esp32s3");
    
    NimBLEDevice::setSecurityAuth(true, true, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_YESNO);
    NimBLEDevice::setPower(9);

    NimBLEServer* pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(&serverCallbacks);
    pServer->advertiseOnDisconnect(true);

    NimBLEAdvertising*      pAdvertising = pServer->getAdvertising();
    NimBLEAdvertisementData advData{};
    advData.setFlags(0x06);
    advData.addServiceUUID(ancsServiceUUID);
    pAdvertising->setAdvertisementData(advData);
    pAdvertising->start();
*/
    //Serial.begin(115200);
    
    //tft.drawString("Advertising started!",5, printY+=h);

void init_BLE()
    {

    uniprint("Запуск BLE сервера...");

    // Инициализация устройства с именем "Registrator"
    NimBLEDevice::init("Registrator");

    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new ServerCallbacks());
    pServer->advertiseOnDisconnect(true); // Автоматически возобновлять поиск после разрыва

    NimBLEService* pService = pServer->createService(SERVICE_UUID);

    // 1. Характеристика TX (отправка данных с ESP32 на телефон)
    //NimBLECharacteristic* 
    pTxCharacteristic = pService->createCharacteristic( CHARACTERISTIC_UUID_TX, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::INDICATE);
    pTxCharacteristic->setCallbacks(new TxCallbacks());
    
    // 2. Характеристика RX (прием данных с телефона на ESP32)
    NimBLECharacteristic* pRxCharacteristic = pService->createCharacteristic( CHARACTERISTIC_UUID_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR );
    pRxCharacteristic->setCallbacks(new RxCallbacks());

    pService->start();

    // Настройка рекламы
    NimBLEAdvertising* pAdvertising = NimBLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(SERVICE_UUID);
    pAdvertising->setName("ESP32_BLE_UART");
    pAdvertising->enableScanResponse(true);
    pAdvertising->start();

    uniprint("Ожидание подключения...");
    }