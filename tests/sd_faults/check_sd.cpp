#include "SdLogger.h"


#include <cassert>
#include <cstring>
#include <iostream>

mock::State mock::state;

int main()
{
    using log_space::Status;
    auto& state = mock::state;
    SdLogger logger;
    assert(!logger.openLogFile("test.csv") && logger.lastStatus() == Status::NotConnected);
    state.mount = false;
    assert(!logger.beginChecked(SdioConfig{}, "/log.csv") && logger.lastStatus() == Status::MountFailed);
    state.mount = true;
    assert(logger.beginChecked(SdioConfig{}, "/log.csv"));
    char record[500];
    memset(record, '1', sizeof(record));
    assert(logger.addBytes(record, sizeof(record)) && !logger.finishUpMessage());
    memset(record, '2', sizeof(record));
    const auto beforeSync = state.syncCalls;
    assert(logger.addBytes(record, sizeof(record)) && logger.finishUpMessage());
    assert(state.syncCalls == beforeSync && state.files["/log.csv"].size() == 512 && logger.pendingBytes() == 488);

    state.allowance = 71;
    state.failWrite = true;
    assert(logger.flush() == 71 && logger.lastStatus() == Status::WriteFailed && logger.pendingBytes() == 417);
    assert(state.syncCalls == beforeSync);
    state.failWrite = false;
    state.allowance = 512;
    state.sync = false;
    assert(logger.flush() == 417 && logger.pendingBytes() == 0 && logger.lastStatus() == Status::SyncFailed);
    assert(state.files["/log.csv"] == std::string(500, '1') + std::string(500, '2'));
    assert(!logger.endChecked() && logger.isConnected() && logger.lastStatus() == Status::SyncFailed);
    state.sync = true;
    assert(!logger.openLogFile("/log.csv/child") && logger.isConnected() && logger.lastStatus() == Status::OpenFailed);
    assert(!logger.openLogFile("/bad/") && logger.isConnected() && logger.lastStatus() == Status::InvalidArgument);
    assert(!logger.openLogFile("") && logger.isConnected());
    assert(logger.openLogFile(logger.getLogFilePath()));
    assert(logger.addMessageField('A') && logger.commitMessage() && logger.endChecked());
    assert(state.files["/log.csv"] == std::string(500, '1') + std::string(500, '2') + 'A');
    logger.setAppend(false);
    assert(logger.beginChecked(SdSpiConfig{}, "/log.csv") && state.files["/log.csv"].empty());
    state.close = false;
    assert(!logger.endChecked() && logger.lastStatus() == Status::CloseFailed && !logger.isConnected());
    state.close = true;

    SdFs sd;
    char path[100];
    assert(!findUniqueFileName(sd, "/normal.csv", path, sizeof(path)) && path[0] == '\0');
    assert(sd.begin(SdioConfig{}));
    state.files["/dir.with.dot/log"] = {};
    state.files["/dir.with.dot/.hidden"] = {};
    state.files["/normal.csv"] = {};
    strcpy(path, "/dir.with.dot/log");
    assert(findUniqueFileName(sd, path, path, sizeof(path)) && std::string(path) == "/dir.with.dot/log(1)");
    assert(findUniqueFileName(sd, "/dir.with.dot/.hidden", path, sizeof(path)) &&
           std::string(path) == "/dir.with.dot/.hidden(1)");
    assert(findUniqueFileName(sd, "/normal.csv", path, sizeof(path)) && std::string(path) == "/normal(1).csv");
    char small[12];
    assert(!findUniqueFileName(sd, "/normal.csv", small, sizeof(small)) && small[0] == '\0');
    assert(!findUniqueFileName(sd, "/dir/..", path, sizeof(path)));
    std::cout << "Mock SD: short writes including cursor-advanced failures, deferred sync, append, close failure, and path checks passed.\n";
}
