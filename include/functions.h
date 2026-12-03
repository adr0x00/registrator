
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