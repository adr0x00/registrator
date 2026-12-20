void printADCerror(Status status) // Handle the error // Print the error
  {
                                      if(status==Status::DataTooLong)             uniprint("ADC err: DataTooLong"); 
                                else  if(status==Status::ReceivedNackOnTxAddress) uniprint("ADC err: ReceivedNackOnTxAddress");
                                else  if(status==Status::ReceivedNackOnTxData)    uniprint("ADC err: ReceivedNackOnTxData");
                                else  if(status==Status::OtherError)              uniprint("ADC err: OtherError");
                                else  if(status==Status::Timeout)                 uniprint("ADC err: Timeout");
                                else  if(status==Status::FailedToRequestBytes)    uniprint("ADC err: FailedToRequestBytes");
                                else  if(status==Status::ChannelOutOfRange)       uniprint("ADC err: ChannelOutOfRange"); 
  }

void save_log_now()
  {
    //формируем имя файла в формате день_месяц_год_час-минута-секунда.log
    RtcDateTime now = Rtc.GetDateTime();
    String filename = (String)"/"+(String)now.Day()+"_"+(String)now.Month()+"_"+(String)now.Year()+"_"+(String)now.Hour()+"-"+(String)now.Minute()+"-"+(String)now.Second()+".log";

    float ADCresult; // Read ADC conversion result
    //формируем средний показатель из мин/макс
    ADCresult=ADCmin+ ((ADCmax-ADCmin)/2); //формируем среднее значение

    // Запись - переделать в функцию writeLog(ADCresult);
    File f = LittleFS.open(filename, "w");
    String fileStr=(String) ADCresult+"," + ADCresult+","+ADCresult+","+ADCresult+";";//для четырех датчиков
    f.println(fileStr);//сохранить в файл
    f.close();//закрыть файл

    uniprint((String)"Сохранен лог "+filename+"          ");
  }

//для подтверждения отправки
//NimBLECharacteristic* pTxChar;
volatile bool txDone = false;
class TxCallbacks : public NimBLECharacteristicCallbacks {
  void onStatus(NimBLECharacteristic*, NimBLEConnInfo&, int code) override { txDone = (code == 0 || code == BLE_HS_EDONE); } }; // 0 или BLE_HS_EDONE — подтверждено, иначе ошибка


bool sendAndWait(const uint8_t* data, size_t len, uint32_t timeoutMs = 2000) { if (len == 0) return true;
                                                                                txDone = false;
                                                                                // ставим в очередь; false — стек перегружен, пробуем ещё
                                                                                while (!pTxCharacteristic->indicate(data, len)) { vTaskDelay(pdMS_TO_TICKS(10)); }
                                                                                uint32_t t0 = millis();
                                                                                // ждём подтверждения
                                                                                while (!txDone && millis() - t0 < timeoutMs) { vTaskDelay(pdMS_TO_TICKS(2)); } 
                                                                                return txDone; }

bool sendNotify(const uint8_t* data, size_t len) {
  // false = очередь стека заполнена — ждём и повторяем
  while (!pTxCharacteristic->notify(data, len)) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return true;
}
                                                                              
void listRoot() { fs::File root = LittleFS.open("/");
                  if (!root || !root.isDirectory()) { uniprint("Не удалось открыть корень"); return; }

                  file_listing_mode=true;
                  fs::File file = root.openNextFile();
                  String answer="File List (5 files): .....";
                  int fileCounter=0;
                  static uint32_t lastSend = 0;

                  //test send many
                  /*
                  if (NimBLEDevice::getServer()->getConnectedCount() > 0 && millis() - lastSend > 3000)
                    {
                      lastSend = millis();
                      const char* msgs[] = {"сообщение 1", "сообщение 2", "сообщение 3"};
                      bool allOk = true;
                      for (auto& m : msgs) {  if (!sendNotify((const uint8_t*)m, strlen(m))) { uniprint((String)"Не доставлено: "+ m);
                                                                                                allOk = false;
                                                                                                break;  // связь умерла — дальше нет смысла слать
                                                                                              }
                                              vTaskDelay(pdMS_TO_TICKS(10)); }
                      if (allOk) uniprint("Все сообщения доставлены");
                    }
                  */
                  //end test


                  //if () {
                  lastSend = millis();
                  bool allOk = true;
                  while (file) {  if (!file.isDirectory() && NimBLEDevice::getServer()->getConnectedCount() > 0/* && millis() - lastSend > 3000*/)
                                                                                {  
                                                                                    fileCounter++;
                                                                                    String filename=(String)file.name() + " ("+file.size()+"kb)";
                                                                                    uniprint((String)"> "+fileCounter+". "+filename);
                                                                                    answer=(String)filename;
                                                                                    const char* msg=answer.c_str();
                                                                                    ///////////send
                                                                                    if (!sendNotify( (const uint8_t*)msg, strlen(msg))) { uniprint((String)"Не доставлено: "+ answer); allOk = false; break; } // связь умерла — дальше нет смысла слать          
                                                                                    vTaskDelay(pdMS_TO_TICKS(500));
                                                                                    ///////////end send
                                                                                    //delay(50);
                                                                                }//end if not folder
                                  file = root.openNextFile(); }//end while

                  vTaskDelay(pdMS_TO_TICKS(1000));
                  
                  uniprint("--------");
                  //send --------
                  answer=(String)"--------";
                  const char* msg=answer.c_str();
                  ///////////send
                  if (!sendNotify( (const uint8_t*)msg, strlen(msg))) { uniprint((String)"Не доставлено: "+ answer); allOk = false; } // связь умерла — дальше нет смысла слать
                  vTaskDelay(pdMS_TO_TICKS(10));
                  //end send --------

                  // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                  //String payload = answer + "\n"; pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length()); pTxCharacteristic->notify(); 
                  root.close();
                  file_listing_mode=false; }//end funct

// Колбэк приема данных от телефона
class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
        std::string rxValue = pCharacteristic->getValue();
        if (rxValue.length() > 0)
            {
                uniprint((String)"Received from BLE: " + rxValue.c_str());//

                //разбор АПИ
                String input=(String)rxValue.c_str();
                input.trim(); // Убираем лишние символы переноса строки
                
                if(input=="list") //отправить по блютус список файлов
                    {
                        uniprint((String)"BLE: Запрошен список файлов");
                        listRoot();
                    }
                else if(input=="savelog") //сохранить лог сейчас
                    {
                        uniprint((String)"BLE: Запрошено сохранение лога");
                        save_log_now();
                        String answer = (String) "log saved" + "\n"; // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                        String payload = answer; pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length()); pTxCharacteristic->notify();
                    }
                else if(input[0]=='g') //get ИМЯ_ФАЙЛА.log year month day hour minute second
                    {
                        input[0]='/';input+=".log";
                        uniprint((String)"BLE: Запрошен лог "+input);//+имя файла
                        // Чтение лога
                        fs:File f = LittleFS.open(input, "r");
                        String answer="";
                        if (f) {  while (f.available())   answer+=(String)f.read()+ ",";
                                                          answer+=(String)          ".";
                                  f.close(); }
                        //доформирование ответа и отправка
                        answer+= (String)"\n"; // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                        String payload = answer; pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length()); pTxCharacteristic->notify();
                    }
                else //если ХЗ что за команда
                    {
                        uniprint((String)"BLE: unknown command: "+input);//+неизвестная команда
                        String answer = (String) input + "\n"; // Добавляем \n, чтобы терминал на телефоне красиво переносил строки
                        String payload = answer; pTxCharacteristic->setValue((uint8_t*)payload.c_str(), payload.length()); pTxCharacteristic->notify();
                    }
            }
    }//end onWrite
};