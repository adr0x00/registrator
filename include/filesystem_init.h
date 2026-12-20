void init_FS()
    {
        if (!LittleFS.begin(true)) {   // true = форматировать, если не смонтирована
                uniprint("Файловая система не смонтировалась");
                return;
            }
        else {  uniprint("Файловая система смонтировалась");
                uniprint((String) "Использовано " + (LittleFS.usedBytes()/1000) + "КБ из "+(LittleFS.totalBytes())/1000+ " КБ");}
    }//end funct