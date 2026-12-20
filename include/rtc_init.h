//rtc init///////////////////////////////////

void init_RTC()
    {
        Rtc.Begin();

        if (!Rtc.GetIsRunning())
            {
                Rtc.SetIsRunning(true);
                RtcDateTime compiled = RtcDateTime(__DATE__, __TIME__);
                Rtc.SetDateTime(compiled);
            }
        else {}//uniprint( "RTC init error" );
    }

