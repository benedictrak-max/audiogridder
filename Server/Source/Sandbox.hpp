/*
 * Copyright (c) 2021 Andreas Pohl
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 *
 * Author: Andreas Pohl
 */

#ifndef Sandbox_hpp
#define Sandbox_hpp

#include <JuceHeader.h>

#include "Utils.hpp"
#include "Message.hpp"

namespace e47 {

class Server;

class SandboxPeer : public LogTagDelegate {
  public:
    SandboxPeer(Server& server);
    ~SandboxPeer();

    using ResponseCallback = std::function<void(const SandboxMessage&)>;

    bool send(const SandboxMessage& msg, ResponseCallback callback = nullptr, bool shouldBlock = false);
    void read(const MemoryBlock& data);

    void terminate() { m_terminated = true; }

  protected:
    Server& m_server;
    std::atomic_bool m_terminated{false};

    virtual bool sendMessage(const MemoryBlock&) = 0;
    virtual void handleMessage(const SandboxMessage&) = 0;

  private:
    HashMap<uint64, ResponseCallback, DefaultHashFunctions, CriticalSection> m_callbacks;

    ENABLE_ASYNC_FUNCTORS();
};

struct SandboxMaster : ChildProcessCoordinator, SandboxPeer {
    SandboxMaster(Server& server, const String& id);

    String id;

    // Info about the client, to be able to give it back its plugins
    uint64 clientId = 0;
    std::atomic<uint16> session{0};
    bool keepLoaded = false;
    bool isLocal = false;
    std::atomic_bool parked{false};
    std::atomic<int64> parkedSince{0};

    void setOnPortReceived(std::function<void(int)> fn) {
        std::lock_guard<std::mutex> lock(m_portMtx);
        m_onPortReceived = std::move(fn);
    }

    // ChildProcessMaster
    void handleConnectionLost() override;
    void handleMessageFromSlave(const MemoryBlock& data) override { read(data); }

  protected:
    // SandboxPeer
    bool sendMessage(const MemoryBlock& data) override { return sendMessageToWorker(data); }
    void handleMessage(const SandboxMessage&) override;

  private:
    std::function<void(int)> m_onPortReceived;
    std::mutex m_portMtx;
};

struct SandboxSlave : ChildProcessWorker, SandboxPeer {
    SandboxSlave(Server& server);

    // ChildProcessSlave
    void handleConnectionMade() override;
    void handleConnectionLost() override;
    void handleMessageFromMaster(const MemoryBlock& data) override { read(data); }

  protected:
    // SandboxPeer
    bool sendMessage(const MemoryBlock& data) override { return sendMessageToCoordinator(data); }
    void handleMessage(const SandboxMessage&) override;
};

}  // namespace e47

#endif  // Sandbox_hpp
