#pragma once
#include "sdk_util.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class Cmd
{
    Connect,
    Disconnect,
    Discover,
    WriteProperty,
    Invoke,
    SetMode,
    SetLock,
    SetActive,
    AddFunctionBlock,
    RemoveFunctionBlock,
    ConnectPort,
    LoadConfig,
    SaveConfig,
    AutoInstance,
    AddInstance,
    RemoveInstance
};

struct DiscoveredDevice
{
    std::string connStr;
    std::string name;
};

// A command's outcome, posted to the interface thread. Plain data plus SDK references; it
// carries no closure and nothing that refers to a view.
struct CmdResult
{
    Cmd cmd = Cmd::Connect;
    bool ok = true;
    std::string error;
    std::string busyKey;
    std::string connStr;
    std::string name;
    std::string path;
    std::string gid;
    std::string title;
    bool automatic = false;
    bool viewOnly = false;
    unsigned long long token = 0;
    daq::DevicePtr device;
    daq::BaseObjectPtr value;
    std::vector<DiscoveredDevice> found;
};

struct Command
{
    Cmd cmd;
    std::string busyKey;
    std::function<void(CmdResult&)> run;
    CmdResult seed;
};

// The single serialised mutation queue. While a command runs it holds the instance lock, which
// the interface thread only ever try-locks, so display reads never overlap a mutation.
class Worker
{
public:
    explicit Worker(std::function<void()> wake);
    ~Worker();

    void post(Command command);
    std::vector<CmdResult> drain();
    std::mutex& instanceLock()
    {
        return instanceLock_;
    }
    // Discards queued commands, lets the running one finish, joins with a bound.
    bool stop(std::chrono::milliseconds bound);

private:
    void run();

    std::function<void()> wake_;
    std::mutex queueLock_;
    std::condition_variable queueCv_;
    std::deque<Command> queue_;
    bool stopping_ = false;
    std::mutex resultLock_;
    std::vector<CmdResult> results_;
    std::mutex instanceLock_;
    std::mutex doneLock_;
    std::condition_variable doneCv_;
    bool done_ = false;
    std::thread thread_;
};
