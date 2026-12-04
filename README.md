# DataLogger

DataLogger builds and buffers CSV or binary records for Arduino streams and SD cards. It queues bytes in fixed storage and preserves the unwritten suffix when a sink accepts only part of a write.

Install **SdFat 2** for the Arduino library build. Include `<DataLogger.h>` for both sinks and the SD path helpers, or `<StreamLogger.h>` for the stream API.

## Stream quick start

```cpp
#include <StreamLogger.h>

StreamLogger log;

void setup()
{
    Serial.begin(115200);
    log.beginChecked(Serial);
}

bool queueSample(uint32_t ticks, float reading)
{
    log.resetMessageIndex();
    return log.addUIntStrMessageField(ticks) &&
           log.addDelimiter() &&
           log.addDoubleStrMessageField(reading, 3) &&
           log.addNewline() &&
           log.commitMessage();
}
```

Call `queueSample()` at your sampling cadence. Call `log.flush()` in a part of the loop where the sink can block. Keep the attached stream alive until `endChecked()` succeeds. Avoid writing status text to the same stream if another program parses the log as data.

## Record and buffer behavior

1. Start a draft with `resetMessageIndex()` and append fields. The logger does not insert separators or newline characters automatically.
2. Call `commitMessage()` to queue the draft without calling the sink. A successful commit consumes the draft. A field error invalidates the whole draft until reset, so an oversized or malformed record cannot silently produce a truncated line.
3. Drain the queue separately. After a short write, inspect `lastStatus()` and retry the drain. Do not resubmit an accepted record.
4. Use `endChecked()` to drain and close. It discards an unfinished draft after successful shutdown. A failed drain leaves the session open for retry.

A record can be up to **500 bytes**, including its framing. The normal output buffer holds **512 bytes**. A committed record may span both buffers. If its tail still occupies the draft buffer, attempts to build another record return `WouldBlock`. Drain first, then reset and start the next draft. `pendingBytes()` counts committed bytes awaiting the sink. It excludes an unfinished draft and bytes already accepted by SdFat but still awaiting sync.

Use one owner for each logger. Serialize calls if separate tasks or interrupts share an instance. Logging takes no heap allocation for queueing. Numeric text formatting depends on the core's formatter, and stream or card I/O can block.

## CSV and binary formats

- Append numbers with `addIntStrMessageField()`, `addUIntStrMessageField()`, and `addDoubleStrMessageField()`. Append arbitrary text with `addCsvText()` to quote fields containing commas, quotes, carriage returns, or line feeds. Use `addBytes()` or the legacy pointer methods when the text is already encoded.
- In binary mode, use fixed-width values with `addMessageField()` or provide explicit bytes with `addBytes()`. Typed fields and binary checksums retain the board's native byte order and representation. The library leaves preambles, lengths, IDs, and other framing to the caller.
- `addChecksumMessageField()` computes the complemented 16-bit sum of the bytes already in the draft. In CSV mode it appends decimal digits. In binary mode it appends the native two-byte value. Call it before appending the newline if the newline should be excluded.

## SD cards and durability

Use `SdLogger::beginChecked(SdioConfig(FIFO_SDIO), path)` with a supported built-in SDIO slot, or pass an `SdSpiConfig` for an SPI adapter. Parent directories are created if needed. The default is append. Set `setAppend(false)` before opening to explicitly truncate an existing file.

| Operation | Effect |
| --- | --- |
| `commitMessage()` | Queues a record in RAM without card I/O. |
| `writePending()` | Writes queued bytes to SdFat without asking the filesystem to sync. |
| `sync()` | Drains the queue and returns whether filesystem sync succeeded. |
| `flush()` | Also drains and syncs. Returns the accepted byte count, with the result of syncing in `lastStatus()`. |
| `endChecked()` | Drains, syncs, and closes, reporting failures. |

For sustained logging, service the buffer where I/O latency is acceptable and sync on a schedule chosen for your acceptable data-loss window. Arduino stream `flush()` on the logger writes to the stream. It does not wait for a USB peer to read the bytes.

## Updating existing sketches

The original `begin()`, `end()`, field methods, and `finishUpMessage()` remain available. `finishUpMessage()` returns whether it attempted an automatic block drain. A later call can retry a block from an earlier record while returning `WouldBlock` for the new draft. Use `lastStatus()` to distinguish a successful enqueue from an error. Automatic full-block SD writes defer filesystem sync. An explicit SD `flush()` still requests a sync, including when the RAM queue is empty.

`joinPath()` reports whether the full join fits. `findUniqueFileName()` reports if it found a free candidate and leaves creating the file to the caller. The original path helpers are still available. An active logger owns its queue and cannot be copied. The protected path arrays now live in `SdLogger` to save RAM in stream loggers. Custom sinks derived directly from `LoggerBase` can supply their own path storage.

The [stream example](examples/StreamExample/) and [SD example](examples/SdExample/) show the checked API. The [validation sketch](tests/datalogger_validation/) accepts `t` over USB to test exact bytes, short writes, and queue performance on Teensy 4.1. Send `s` to probe its built-in slot and, if a usable card is present, write and read a newly reserved scratch file. The public headers include Doxygen and editor-hover comments.

From the library directory, build the [host fault test](tests/sd_faults/) to exercise SD write and sync failures with an in-memory SdFat stand-in:

```sh
g++ -std=c++11 -Itests/sd_faults -Isrc tests/sd_faults/check_sd.cpp src/Base.cpp src/SdLogger.cpp src/sdutils.cpp -o sd_faults
./sd_faults
```
