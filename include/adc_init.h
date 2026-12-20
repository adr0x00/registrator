void init_ADC()
    {
        //инит ADC
        Wire.begin(42, 41); // SDA = 42, SCL = 41// Initialize I2C communication
        if (!adc.isConnected())   { uniprint( (String) "ADC connect error"); } // Check if the ADC is connected
        else                      { uniprint( (String) "ADC connected"); }
        status = adc.init();// Initialize the ADC
        if (status != Status::Ok) { printADCerror(status); }
        else                      { uniprint( (String) "ADC initialized"); }// Print the error      
    
        // Start a single-shot conversion using the current Mux configuration
        Status status = adc.startContinuousConversion(3);//вход 3 //startSingleShotConversion();
        if (status != Status::Ok) { printADCerror(status); }
        else                      { uniprint( (String) "Conversation started"); }// Print the error      
    }

    