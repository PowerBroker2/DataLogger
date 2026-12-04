#include <StreamLogger.h>

StreamLogger logger;
uint32_t lastRecord;

void setup()
{
    Serial.begin(115200);
    logger.beginChecked(Serial);
    lastRecord = millis();
}

void loop()
{
    const uint32_t now = millis();
    if (!Serial || now - lastRecord < 1000)
        return;
    lastRecord = now;

    // Drain an earlier short write before generating another record.
    if (logger.pendingBytes() != 0)
    {
        logger.flush();
        if (logger.lastStatus() != log_space::Status::Ok)
            return;
    }

    logger.resetMessageIndex();
    if (logger.addUIntStrMessageField(micros()) &&
        logger.addDelimiter() && logger.addCsvText("USB, sample") &&
        logger.addDelimiter() && logger.addChecksumMessageField() &&
        logger.addNewline() && logger.commitMessage())
        logger.flush();
}
