/*
 * Copyright (c) 2020 Andreas Pohl
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 *
 * Author: Andreas Pohl
 */

#if defined(AG_PLUGIN) || defined(AG_SERVER)

#include "Message.hpp"
#include <sys/types.h>
#include <cstddef>
#include "Metrics.hpp"

#ifdef JUCE_WINDOWS
#include <winsock2.h>
#include <mstcpip.h>
#include <windows.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <fcntl.h>
#include <poll.h>
#endif

namespace e47 {

bool send(StreamingSocket* socket, const char* data, int size, MessageHelper::Error* e, Meter* metric) {
    setLogTagStatic("send");
    traceScope();
    if (nullptr != socket && socket->isConnected()) {
        int toWrite = size;
        int offset = 0;
        int maxTries = 10;
        do {
            int ret = socket->waitUntilReady(false, 100);
            if (ret < 0) {
                MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
                traceln("waitUntilReady failed: E_SYSCALL");
                return false;  // error
            } else if (ret > 0) {
                int len = socket->write(data + offset, toWrite);
                if (len < 0) {
                    MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
                    traceln("write failed: E_SYSCALL");
                    return false;
                }
                offset += len;
                toWrite -= len;
            } else {
                maxTries--;
            }
        } while (toWrite > 0 && maxTries > 0);
        if (toWrite > 0) {
            MessageHelper::seterr(e, MessageHelper::E_TIMEOUT);
            traceln("failed: E_TIMEOUT");
            return false;
        }
        if (nullptr != metric) {
            metric->increment((uint32)size);
        }
        return true;
    } else {
        MessageHelper::seterr(e, MessageHelper::E_STATE);
        traceln("failed: E_STATE");
        return false;
    }
}

bool read(StreamingSocket* socket, void* data, int size, int timeoutMilliseconds, MessageHelper::Error* e,
          Meter* metric) {
    setLogTagStatic("read");
    traceScope();
    if (timeoutMilliseconds == 0) {
        traceln("warning, blocking read");
    }
    MessageHelper::seterr(e, MessageHelper::E_NONE);
    if (nullptr == socket || !socket->isConnected()) {
        MessageHelper::seterr(e, MessageHelper::E_STATE);
        traceln("failed: E_STATE");
        return false;
    }
    auto now = Time::getMillisecondCounterHiRes();
    auto until = now;
    if (timeoutMilliseconds > 0) {
        until += timeoutMilliseconds;
    }
    int toRead = size;
    while (toRead > 0 && now <= until) {
        int ret = socket->waitUntilReady(true, 100);
        if (ret < 0) {
            MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
            traceln("waitUntilReady failed: E_SYSCALL");
            return false;  // error
        } else if (ret > 0) {
            int len = socket->read(static_cast<char*>(data) + size - toRead, toRead, timeoutMilliseconds == 0);
            if (len < 0) {
#ifdef JUCE_WINDOWS
                bool isError = timeoutMilliseconds == 0 || WSAGetLastError() != WSAEWOULDBLOCK;
#else
                bool isError = timeoutMilliseconds == 0 || errno != EAGAIN;
#endif
                if (isError) {
                    MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
                    traceln("read failed: E_SYSCALL");
                    return false;
                }
            } else if (len == 0) {
                MessageHelper::seterr(e, MessageHelper::E_DATA);
                traceln("failed: E_DATA");
                return false;
            }
            toRead -= len;
        }
        now = Time::getMillisecondCounterHiRes();
    }
    if (toRead == 0) {
        if (nullptr != metric) {
            metric->increment((uint32)size);
        }
        return true;
    } else {
        MessageHelper::seterr(e, MessageHelper::E_TIMEOUT);
        traceln("failed: E_TIMEOUT");
        return false;
    }
}

bool sendWhileReading(StreamingSocket* socket, const char* data, int size, std::function<bool()> abortFn,
                      MessageHelper::Error* e, Meter* metric) {
    setLogTagStatic("send");
    traceScope();
    int offset = 0;
    int maxTries = 10;
    while (offset < size) {
        if (nullptr == socket || !socket->isConnected() || (nullptr != abortFn && abortFn())) {
            MessageHelper::seterr(e, MessageHelper::E_STATE);
            return false;
        }
        auto handle = socket->getRawSocketHandle();
#ifdef JUCE_WINDOWS
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET((SOCKET)handle, &wset);
        struct timeval tv = {0, 100000};
        int ret = select((int)handle + 1, nullptr, &wset, nullptr, &tv);
#else
        pollfd pfd = {handle, POLLOUT, 0};
        int ret = poll(&pfd, 1, 100);
        if (ret < 0 && errno == EINTR) {
            continue;
        }
#endif
        if (ret < 0) {
            MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
            return false;
        }
        if (ret == 0) {
            if (--maxTries == 0) {
                MessageHelper::seterr(e, MessageHelper::E_TIMEOUT);
                return false;
            }
            continue;
        }
#if defined(MSG_NOSIGNAL)
        const int flags = MSG_NOSIGNAL;
#else
        const int flags = 0;
#endif
#ifdef JUCE_WINDOWS
        auto len = (int)::send((SOCKET)handle, data + offset, size - offset, flags);
#else
        auto len = (int)::send(handle, data + offset, (size_t)(size - offset), flags);
#endif
        if (len < 0) {
#ifdef JUCE_WINDOWS
            bool isError = WSAGetLastError() != WSAEWOULDBLOCK;
#else
            bool isError = errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR;
#endif
            if (isError) {
                MessageHelper::seterr(e, MessageHelper::E_SYSCALL);
                return false;
            }
        } else {
            offset += len;
            maxTries = 10;
        }
    }
    if (nullptr != metric) {
        metric->increment((uint32)size);
    }
    return true;
}

void setupAudioSocket(StreamingSocket* socket) {
    if (nullptr != socket && socket->isConnected()) {
        auto handle = socket->getRawSocketHandle();
        // JUCE limits the buffers to 64k, which is less than a single block with 32 channels
        int size = 512 * 1024;
        setsockopt(handle, SOL_SOCKET, SO_RCVBUF, (const char*)&size, sizeof(size));
        setsockopt(handle, SOL_SOCKET, SO_SNDBUF, (const char*)&size, sizeof(size));
#if defined(SO_NOSIGPIPE)
        int on = 1;
        setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, (const char*)&on, sizeof(on));
#endif
    }
}

void setKeepAlive(StreamingSocket* socket) {
    if (nullptr == socket || !socket->isConnected()) {
        return;
    }
    auto handle = socket->getRawSocketHandle();
#ifdef JUCE_WINDOWS
    tcp_keepalive ka;
    ka.onoff = 1;
    ka.keepalivetime = 30000;
    ka.keepaliveinterval = 3000;  // the number of probes is 10
    DWORD ret = 0;
    WSAIoctl((SOCKET)handle, SIO_KEEPALIVE_VALS, &ka, sizeof(ka), nullptr, 0, &ret, nullptr, nullptr);
#else
    int on = 1, idle = 30, interval = 3, count = 10;
    setsockopt(handle, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
#ifdef JUCE_MAC
    setsockopt(handle, IPPROTO_TCP, TCP_KEEPALIVE, &idle, sizeof(idle));
#else
    setsockopt(handle, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
#endif
    setsockopt(handle, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval));
    setsockopt(handle, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count));
#endif
}

bool setNonBlocking(int handle) noexcept {
#ifdef JUCE_WINDOWS
    DWORD nonBlocking = 1;
    return ioctlsocket(handle, FIONBIO, &nonBlocking) == 0;
#else
    int socketFlags = fcntl(handle, F_GETFL, 0);
    if (socketFlags == -1) {
        return false;
    }
    socketFlags &= ~O_NONBLOCK;
    return fcntl(handle, F_SETFL, socketFlags) == 0;
#endif
}

StreamingSocket* accept(StreamingSocket* master, int timeoutMs, std::function<bool()> abortFn) {
    if (nullptr != master) {
        TimeStatistic::Timeout timeout(timeoutMs);
        do {
            if (master->waitUntilReady(true, 20) > 0) {
                auto sock = master->waitForNextConnection();
                if (nullptr != sock) {
                    return sock;
                }
            }
            if (nullptr != abortFn && abortFn()) {
                return nullptr;
            }
        } while (timeout.getMillisecondsLeft() > 0);
    }
    return nullptr;
}

}  // namespace e47

#endif
