#include <DataLogger.h>

SdLogger logger;
uint32_t lastRecord;
uint32_t lastSync;
bool ready;

void setup()
{
    Serial.begin(115200);
#if defined(ARDUINO_TEENSY41) || defined(ARDUINO_TEENSY40) || defined(ARDUINO_TEENSY36)
    ready = logger.beginChecked(SdioConfig(FIFO_SDIO), "logs/example.csv");
#else
    ready = logger.beginChecked(SdSpiConfig(SS, SHARED_SPI), "logs/example.csv");
#endif
    if (!ready)
    {
        Serial.print("SD open status: ");
        Serial.println(static_cast<unsigned int>(logger.lastStatus()));
    }

    lastRecord = lastSync = millis();
}

void loop()
{
    if (!ready)
        return;
    const uint32_t now = millis();
    if (now - lastRecord < 100)
        return;
    lastRecord = now;

    if (logger.pendingBytes() >= log_space::BUFF_SIZE)
    {
        logger.writePending();
        if (logger.lastStatus() != log_space::Status::Ok)
            return;
    }

    logger.resetMessageIndex();
    if (logger.addUIntStrMessageField(micros()) &&
        logger.addDelimiter() && logger.addCsvText("SD sample") &&
        logger.addDelimiter() && logger.addChecksumMessageField() && logger.addNewline())
        logger.commitMessage();

    if (now - lastSync >= 1000)
    {
        lastSync = now;
        if (!logger.sync())
        {
            Serial.print("SD sync status: ");
            Serial.println(static_cast<unsigned int>(logger.lastStatus()));
        }
    }
}
