/*
 * Copyright (c) 2020 Andreas Pohl
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 *
 * Author: Andreas Pohl
 */

#include "Worker.hpp"
#include "Server.hpp"
#include "Processor.hpp"
#include "KeyAndMouse.hpp"
#include "Defaults.hpp"
#include "App.hpp"
#include "CPUInfo.hpp"
#include "ChannelSet.hpp"

#if defined(JUCE_MAC) || defined(JUCE_LINUX)
#include <sys/socket.h>
#include <fcntl.h>
#else
#include <windows.h>
#endif

namespace e47 {

std::atomic_uint32_t Worker::count{0};
std::atomic_uint32_t Worker::runCount{0};

Worker::Worker(std::shared_ptr<StreamingSocket> masterSocket, const HandshakeRequest& cfg, int sandboxModeRuntime,
               std::shared_ptr<ProcessorChain> kept, bool sameSession)
    : Thread("Worker"),
      LogTag("worker"),
      m_masterSocket(masterSocket),
      m_cfg(cfg),
      m_audio(std::make_shared<AudioWorker>(this)),
      m_screen(std::make_shared<ScreenWorker>(this)),
      m_msgFactory(this),
      m_sandboxModeRuntime(sandboxModeRuntime),
      m_kept(std::move(kept)),
      m_sameSession(sameSession),
      m_keyWatcher(std::make_unique<KeyWatcher>(this)),
      m_clipboardTracker(std::make_unique<ClipboardTracker>(this)) {
    traceScope();
    initAsyncFunctors();
    count++;
}

Worker::~Worker() {
    traceScope();
    stopAsyncFunctors();
    if (nullptr != m_cmdIn && m_cmdIn->isConnected()) {
        m_cmdIn->close();
    }
    waitForThreadAndLog(this, this);
    m_notifier.stop();
    m_cmdIn.reset();
    m_cmdOut.reset();
    m_audio.reset();
    m_screen.reset();
    m_keyWatcher.reset();
    m_clipboardTracker.reset();
    count--;
}

void Worker::run() {
    traceScope();
    runCount++;
    setLogTagExtra("client:" + String::toHexString(m_cfg.clientId));

    getApp()->setWorkerErrorCallback(getThreadId(), [this](const String& err) {
        if (isThreadRunning()) {
            sendError(err);
        }
    });

    m_noPluginListFilter = m_cfg.isFlag(HandshakeRequest::NO_PLUGINLIST_FILTER);

    // set master socket non-blocking
    if (!setNonBlocking(m_masterSocket->getRawSocketHandle())) {
        logln("failed to set master socket non-blocking");
    }

    bool wantsScreen = m_sandboxModeRuntime != Server::SANDBOX_PLUGIN;
    std::unique_ptr<StreamingSocket> audioSock, screenSock;

    if (m_cfg.isFlag(HandshakeRequest::SOCKET_ROLES)) {
        // The connections can arrive in any order
        for (int i = 0; i < 4; i++) {
            std::unique_ptr<StreamingSocket> sock(accept(m_masterSocket.get(), i == 0 ? 5000 : 2000));
            uint32 role = 0;
            if (nullptr == sock || !e47::read(sock.get(), &role, sizeof(role), 2000)) {
                break;
            }
            switch (role) {
                case ROLE_CMD_IN:
                    m_cmdIn = std::move(sock);
                    break;
                case ROLE_CMD_OUT:
                    m_cmdOut = std::move(sock);
                    break;
                case ROLE_AUDIO:
                    audioSock = std::move(sock);
                    break;
                case ROLE_SCREEN:
                    screenSock = std::move(sock);
                    break;
                default:
                    logln("connection with an unknown role " << (int64)role);
            }
        }
    } else {
        m_cmdIn.reset(accept(m_masterSocket.get(), 5000));
        if (nullptr != m_cmdIn && m_cmdIn->isConnected()) {
            m_cmdOut.reset(accept(m_masterSocket.get(), 2000));
            audioSock.reset(accept(m_masterSocket.get(), 2000));
            if (wantsScreen) {
                screenSock.reset(accept(m_masterSocket.get(), 2000));
            }
        }
    }

    if (nullptr != m_cmdIn && m_cmdIn->isConnected()) {
        logln("client connected " << m_cmdIn->getHostName());
        setKeepAlive(m_cmdIn.get());
    } else {
        logln("no client, giving up");
        return;
    }

    // command sending socket
    if (nullptr == m_cmdOut || !m_cmdOut->isConnected()) {
        logln("failed to establish command connection");
        m_cmdIn->close();
        return;
    }
    m_notifier.startThread();

    // start audio processing
    if (nullptr != audioSock && audioSock->isConnected()) {
        m_audio->init(std::move(audioSock), m_cfg, std::move(m_kept));
        RealtimeOptions opts;
        opts.workDurationMs = (uint32)lround(m_cfg.samplesPerBlock / m_cfg.sampleRate * 1000) - 1;
        m_audio->startRealtimeThread(opts);
    } else {
        logln("failed to establish audio connection");
    }

    // start screen capturing
    if (wantsScreen) {
        if (nullptr != screenSock && screenSock->isConnected()) {
            m_screen->init(std::move(screenSock));
            m_screen->startThread();
        } else {
            logln("failed to establish screen connection");
        }
    }

    m_masterSocket->close();
    m_masterSocket.reset();

    // send list of plugins
    if (m_sandboxModeRuntime != Server::SANDBOX_PLUGIN) {
        auto msgPL = std::make_shared<Message<PluginList>>(this);
        handleMessage(msgPL);
    }

    // enter message loop
    logln("command processor started");
    bool keepLoaded = m_cfg.isFlag(HandshakeRequest::KEEP_LOADED);
    while (!threadShouldExit() && nullptr != m_cmdIn && m_cmdIn->isConnected() && m_audio->isOkNoLock() &&
           m_screen->isOkNoLock()) {
        MessageHelper::Error e;
        std::shared_ptr<Message<Any>> msg;
        msg = m_msgFactory.getNextMessage(m_cmdIn.get(), &e);
        if (nullptr != msg) {
            if (keepLoaded) {
                auto type = msg->getType();
                if (type != AddPlugin::Type && type != BypassPlugin::Type && type != UnbypassPlugin::Type) {
                    // the client is done with loading its plugins
                    m_audio->unloadUnused();
                }
            }
            switch (msg->getType()) {
                case Quit::Type:
                    handleMessage(Message<Any>::convert<Quit>(msg));
                    break;
                case AddPlugin::Type:
                    handleMessage(Message<Any>::convert<AddPlugin>(msg));
                    break;
                case DelPlugin::Type:
                    handleMessage(Message<Any>::convert<DelPlugin>(msg));
                    break;
                case EditPlugin::Type:
                    handleMessage(Message<Any>::convert<EditPlugin>(msg));
                    break;
                case HidePlugin::Type:
                    handleMessage(Message<Any>::convert<HidePlugin>(msg));
                    break;
                case Mouse::Type:
                    handleMessage(Message<Any>::convert<Mouse>(msg));
                    break;
                case Key::Type:
                    handleMessage(Message<Any>::convert<Key>(msg));
                    break;
                case GetPluginSettings::Type:
                    handleMessage(Message<Any>::convert<GetPluginSettings>(msg));
                    break;
                case GetPluginSettingsIfChanged::Type:
                    handleMessage(Message<Any>::convert<GetPluginSettingsIfChanged>(msg));
                    break;
                case SetPluginSettings::Type:
                    handleMessage(Message<Any>::convert<SetPluginSettings>(msg));
                    break;
                case BypassPlugin::Type:
                    handleMessage(Message<Any>::convert<BypassPlugin>(msg));
                    break;
                case UnbypassPlugin::Type:
                    handleMessage(Message<Any>::convert<UnbypassPlugin>(msg));
                    break;
                case ExchangePlugins::Type:
                    handleMessage(Message<Any>::convert<ExchangePlugins>(msg));
                    break;
                case RecentsList::Type:
                    handleMessage(Message<Any>::convert<RecentsList>(msg));
                    break;
                case Preset::Type:
                    handleMessage(Message<Any>::convert<Preset>(msg));
                    break;
                case ParameterValue::Type:
                    handleMessage(Message<Any>::convert<ParameterValue>(msg));
                    break;
                case GetParameterValue::Type:
                    handleMessage(Message<Any>::convert<GetParameterValue>(msg));
                    break;
                case GetAllParameterValues::Type:
                    handleMessage(Message<Any>::convert<GetAllParameterValues>(msg));
                    break;
                case UpdateScreenCaptureArea::Type:
                    handleMessage(Message<Any>::convert<UpdateScreenCaptureArea>(msg));
                    break;
                case Rescan::Type:
                    handleMessage(Message<Any>::convert<Rescan>(msg));
                    break;
                case Restart::Type:
                    handleMessage(Message<Any>::convert<Restart>(msg));
                    break;
                case CPULoad::Type:
                    handleMessage(Message<Any>::convert<CPULoad>(msg));
                    break;
                case PluginList::Type:
                    handleMessage(Message<Any>::convert<PluginList>(msg));
                    break;
                case GetScreenBounds::Type:
                    handleMessage(Message<Any>::convert<GetScreenBounds>(msg));
                    break;
                case Clipboard::Type:
                    handleMessage(Message<Any>::convert<Clipboard>(msg));
                    break;
                case SetMonoChannels::Type:
                    handleMessage(Message<Any>::convert<SetMonoChannels>(msg));
                    break;
                default:
                    logln("unknown message type " << msg->getType());
            }
        } else if (e.code != MessageHelper::E_TIMEOUT) {
            logln("failed to get next message: " << e.toString());
            break;
        }
    }

    m_disconnected = true;
    getApp()->setWorkerErrorCallback(getThreadId(), nullptr);

    if (nullptr != m_screen) {
        if (m_activeEditorIdx > -1) {
            m_screen->hideEditor();
        }
        m_screen->shutdown();
        m_screen->waitForThreadToExit(-1);
    }

    if (nullptr != m_audio) {
        m_audio->shutdown();
        m_audio->waitForThreadToExit(-1);
    }

    logln("command processor terminated");
    runCount--;
}

void Worker::shutdown() {
    traceScope();
    signalThreadShouldExit();
}

void Worker::handleMessage(std::shared_ptr<Message<Quit>> /* msg */) {
    traceScope();
    m_quit = true;
    shutdown();
}

void Worker::handleMessage(std::shared_ptr<Message<AddPlugin>> msg) {
    traceScope();
    auto jmsg = pPLD(msg).getJson();
    auto id = jsonGetValue(jmsg, "id", String());
    auto settings = jsonGetValue(jmsg, "settings", String());
    auto layout = jsonGetValue(jmsg, "layout", String());
    auto monoChannels = jsonGetValue(jmsg, "monoChannels", 0ull);
    // The client did not restore any state since it was connected the last time, so what we have in memory is newer
    bool keepState = m_sameSession && jsonGetValue(jmsg, "keepState", false);

    logln("adding plugin " << id << "...");

    String err;
    bool wasSidechainDisabled = m_audio->isSidechainDisabled();
    // The client did not send the settings, as we should have the plugin in memory. They can be large and many clients
    // tend to reconnect at the same time.
    bool canAsk = jsonGetValue(jmsg, "askSettings", false);
    bool needSettings = false;
    bool success = false;
    if (!canAsk || keepState) {
        success = m_audio->addPlugin(id, settings, layout, monoChannels, err, keepState,
                                     canAsk ? &needSettings : nullptr);
    } else {
        needSettings = true;
    }
    if (!success && !needSettings) {
        logln("error: " << err);
    }
    std::shared_ptr<Processor> proc;
    json jresult;
    jresult["success"] = success;
    jresult["err"] = err.toStdString();
    jresult["needSettings"] = needSettings;
    if (success) {
        if ((proc = m_audio->getProcessor(m_audio->getSize() - 1))) {
            jresult["latency"] = m_audio->getLatencySamples();
            jresult["disabledSideChain"] = !wasSidechainDisabled && m_audio->isSidechainDisabled();
            jresult["name"] = proc->getName().toStdString();
            jresult["hasEditor"] = proc->hasEditor();
            jresult["supportsDoublePrecision"] = proc->supportsDoublePrecisionProcessing();
            jresult["channelInstances"] = proc->getChannelInstances();
            auto ts = proc->getTailLengthSeconds();
            if (ts == std::numeric_limits<double>::infinity()) {
                ts = 0.0;
            }
            jresult["tailSeconds"] = ts;
            jresult["numOutputChannels"] = proc->getTotalNumOutputChannels();
            proc->setCallbacks(
                [this, ctx = getAsyncContext()](int idx, int channel, int paramIdx, float val) mutable {
                    ctx.execute(
                        [this, idx, channel, paramIdx, val] { sendParamValueChange(idx, channel, paramIdx, val); });
                },
                [this, ctx = getAsyncContext()](int idx, int channel, int paramIdx, bool gestureIsStarting) mutable {
                    ctx.execute([this, idx, channel, paramIdx, gestureIsStarting] {
                        sendParamGestureChange(idx, channel, paramIdx, gestureIsStarting);
                    });
                },
                [this, ctx = getAsyncContext()](Message<Key>& m) mutable {
                    ctx.execute([this, &m] {
                        auto* keys = PLD(m).getKeyCodes();
                        sendKeys(std::vector<uint16_t>(keys, keys + PLD(m).getKeyCount()));
                    });
                },
                [this, ctx = getAsyncContext()](int idx, bool ok, const String& procErr) mutable {
                    ctx.execute([this, idx, ok, &procErr] { sendStatusChange(idx, ok, procErr); });
                });
        } else {
            logln("error: getProcessor returned nullptr");
            jresult["success"] = success = false;
            jresult["err"] = "failed to load processor after adding";
        }
    }
    Message<AddPluginResult> msgResult(this);
    PLD(msgResult).setJson(jresult);
    if (!msgResult.send(m_cmdIn.get())) {
        logln("failed to send result");
        m_cmdIn->close();
        return;
    }
    logln("..." << (success ? "ok" : needSettings ? "waiting for the settings" : "failed"));
    if (!success) {
        return;
    }
    logln("sending presets...");
    String presets;
    bool first = true;
    for (int i = 0; i < proc->getNumPrograms(); i++) {
        if (first) {
            first = false;
        } else {
            presets << "|";
        }
        presets << proc->getProgramName(i);
    }
    Message<Presets> msgPresets(this);
    msgPresets.payload.setString(presets);
    if (!msgPresets.send(m_cmdIn.get())) {
        logln("failed to send Presets message");
        m_cmdIn->close();
        return;
    }
    logln("...ok");
    logln("sending parameters...");
    Message<Parameters> msgParams(this);
    PLD(msgParams).setJson(proc->getParameters());
    if (!msgParams.send(m_cmdIn.get())) {
        logln("failed to send Parameters message");
        m_cmdIn->close();
        return;
    }
    logln("...ok");
    m_audio->addToRecentsList(id, m_cmdIn->getHostName());
}

void Worker::handleMessage(std::shared_ptr<Message<DelPlugin>> msg) {
    traceScope();
    int idx = pPLD(msg).getNumber();
    if (idx == m_activeEditorIdx) {
        if (auto srv = getApp()->getServer()) {
            srv->sandboxHideEditor();
        }
        m_screen->hideEditor();
        m_clipboardTracker->stop();
        m_activeEditorIdx = -1;
    }
    m_audio->delPlugin(idx);
    // send new updated latency samples back
    m_msgFactory.sendResult(m_cmdIn.get(), m_audio->getLatencySamples());
}

void Worker::handleMessage(std::shared_ptr<Message<EditPlugin>> msg) {
    traceScope();
    int idx = pDATA(msg)->index;
    if (auto proc = m_audio->getProcessor(idx)) {
        if (auto srv = getApp()->getServer()) {
            srv->sandboxShowEditor();
            m_screen->showEditor(getThreadId(), proc, pDATA(msg)->channel, pDATA(msg)->x, pDATA(msg)->y,
                                 [this, idx] { sendHideEditor(idx); });
            m_activeEditorIdx = idx;
            if (srv->getScreenLocalMode()) {
                runOnMsgThreadAsync([this] { getApp()->addKeyListener(getThreadId(), m_keyWatcher.get()); });
            } else if (!srv->getScreenCapturingOff()) {
                m_clipboardTracker->start();
            }
        }
    }
}

void Worker::handleMessage(std::shared_ptr<Message<HidePlugin>> /* msg */, bool fromMaster) {
    traceScope();
    if (m_activeEditorIdx > -1) {
        if (!fromMaster) {
            if (auto srv = getApp()->getServer()) {
                srv->sandboxHideEditor();
            }
        }
        m_screen->hideEditor();
        m_clipboardTracker->stop();
        m_activeEditorIdx = -1;
    }
    logln("hiding done (worker)");
}

void Worker::handleMessage(std::shared_ptr<Message<Mouse>> msg) {
    traceScope();
    auto ev = *pDATA(msg);
    runOnMsgThreadAsync([this, ev] {
        traceScope();
        if (m_activeEditorIdx > -1) {
            auto point = getApp()->localPointToGlobal(getThreadId(), Point<float>(ev.x, ev.y));
            if (ev.type == MouseEvType::WHEEL) {
                mouseScrollEvent(point.x, point.y, ev.deltaX, ev.deltaY, ev.isSmooth);
            } else {
                uint64_t flags = 0;
                if (ev.isShiftDown) {
                    setShiftKey(flags);
                }
                if (ev.isCtrlDown) {
                    setControlKey(flags);
                }
                if (ev.isAltDown) {
                    setAltKey(flags);
                }
                mouseEvent(ev.type, point.x, point.y, flags);
            }
        }
    });
}

void Worker::handleMessage(std::shared_ptr<Message<Key>> msg) {
    traceScope();
    runOnMsgThreadAsync([this, msg] {
        traceScope();
        if (m_activeEditorIdx > -1) {
            auto* codes = pPLD(msg).getKeyCodes();
            auto num = pPLD(msg).getKeyCount();
            uint16_t key = 0;
            uint64_t flags = 0;
            for (int i = 0; i < num; i++) {
                if (isShiftKey(codes[i])) {
                    setShiftKey(flags);
                } else if (isControlKey(codes[i])) {
                    setControlKey(flags);
                } else if (isAltKey(codes[i])) {
                    setAltKey(flags);
                } else if (isCopyKey(codes[i])) {
                    setCopyKeys(key, flags);
                } else if (isPasteKey(codes[i])) {
                    setPasteKeys(key, flags);
                } else if (isCutKey(codes[i])) {
                    setCutKeys(key, flags);
                } else if (isSelectAllKey(codes[i])) {
                    setSelectAllKeys(key, flags);
                } else {
                    key = codes[i];
                }
            }
            keyEventDown(key, flags);
            keyEventUp(key, flags);
        }
    });
}

void Worker::handleMessage(std::shared_ptr<Message<GetPluginSettings>> msg) {
    traceScope();
    String settings;
    if (auto proc = m_audio->getProcessor(pPLD(msg).getNumber())) {
        // Load plugin state on the message thread
        proc->getStateInformation(settings);
    } else {
        logln("error: failed to read plugin settings: invalid index " << pPLD(msg).getNumber());
    }
    Message<PluginSettings> ret(this);
    PLD(ret).setString(settings);
    ret.send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<GetPluginSettingsIfChanged>> msg) {
    traceScope();
    auto jmsg = pPLD(msg).getJson();
    int idx = jsonGetValue(jmsg, "idx", -1);
    String settings;
    if (auto proc = m_audio->getProcessor(idx)) {
        proc->getStateInformation(settings);
    } else {
        logln("error: failed to read plugin settings: invalid index " << idx);
    }
    if (GetPluginSettingsIfChanged::getHash(settings) == jsonGetValue(jmsg, "hash", (uint64)0)) {
        settings.clear();
    }
    Message<PluginSettings> ret(this);
    PLD(ret).setString(settings);
    ret.send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<SetPluginSettings>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pPLD(msg).getNumber())) {
        Message<PluginSettings> msgSettings(this);
        if (!msgSettings.read(m_cmdIn.get())) {
            logln("failed to read PluginSettings message");
            m_cmdIn->close();
            return;
        }
        auto settings = PLD(msgSettings).getString();
        if (settings.length() > 0) {
            proc->setStateInformation(settings);
        } else {
            logln("warning: empty settings message");
        }
    }
}

void Worker::handleMessage(std::shared_ptr<Message<BypassPlugin>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pPLD(msg).getNumber())) {
        proc->suspendProcessing(true);
    }
}

void Worker::handleMessage(std::shared_ptr<Message<UnbypassPlugin>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pPLD(msg).getNumber())) {
        proc->suspendProcessing(false);
    }
}

void Worker::handleMessage(std::shared_ptr<Message<ExchangePlugins>> msg) {
    traceScope();
    m_audio->exchangePlugins(pDATA(msg)->idxA, pDATA(msg)->idxB);
}

void Worker::handleMessage(std::shared_ptr<Message<RecentsList>> msg) {
    traceScope();
    auto list = m_audio->getRecentsList(m_cmdIn->getHostName());
    pPLD(msg).setString(list);
    msg->send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<Preset>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pDATA(msg)->idx)) {
        proc->setCurrentProgram(pDATA(msg)->preset, pDATA(msg)->channel);
    }
}

void Worker::handleMessage(std::shared_ptr<Message<ParameterValue>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pDATA(msg)->idx)) {
        proc->setParameterValue(pDATA(msg)->channel, pDATA(msg)->paramIdx, pDATA(msg)->value);
    }
}

void Worker::handleMessage(std::shared_ptr<Message<GetParameterValue>> msg) {
    traceScope();
    Message<ParameterValue> ret(this);
    DATA(ret)->idx = pDATA(msg)->idx;
    DATA(ret)->paramIdx = pDATA(msg)->paramIdx;
    DATA(ret)->value = m_audio->getParameterValue(pDATA(msg)->channel, pDATA(msg)->idx, pDATA(msg)->paramIdx);
    ret.send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<GetAllParameterValues>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pPLD(msg).getNumber())) {
        for (auto& param : proc->getAllParamaterValues()) {
            Message<ParameterValue> ret(this);
            DATA(ret)->idx = pPLD(msg).getNumber();
            DATA(ret)->paramIdx = param.paramIdx;
            DATA(ret)->value = param.value;
            DATA(ret)->channel = param.channel;
            ret.send(m_cmdIn.get());
        }
    }
}

void Worker::handleMessage(std::shared_ptr<Message<UpdateScreenCaptureArea>> msg) {
    traceScope();
    getApp()->updateScreenCaptureArea(getThreadId(), pPLD(msg).getNumber());
}

void Worker::handleMessage(std::shared_ptr<Message<Rescan>> msg) {
    traceScope();
    bool wipe = pPLD(msg).getNumber() == 1;
    runOnMsgThreadAsync([this, wipe] {
        traceScope();
        if (wipe) {
            if (auto srv = getApp()->getServer()) {
                srv->saveKnownPluginList(true);
            }
        }
        getApp()->restartServer(true);
    });
}

void Worker::handleMessage(std::shared_ptr<Message<Restart>> /*msg*/) {
    traceScope();
    runOnMsgThreadAsync([this] {
        traceScope();
        getApp()->prepareShutdown(App::EXIT_RESTART);
    });
}

void Worker::handleMessage(std::shared_ptr<Message<CPULoad>> msg) {
    traceScope();
    pPLD(msg).setFloat(CPUInfo::getUsage());
    msg->send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<PluginList>> msg) {
    traceScope();

    json jlist = json::array();

    auto srv = getApp()->getServer();

    if (nullptr != srv) {
        bool isFxChain = m_cfg.channelsIn > 0;

        auto& pluginList = getApp()->getPluginList();
        for (auto& plugin : pluginList.getTypes()) {
            auto jplug = Processor::createJson(plugin);
            auto pluginId = Processor::createPluginID(plugin);
            int pluginChIn = 0, pluginChOut = 0;
            bool hasMono = false;

            // add layouts, that match the number of output channels
            auto& layouts = srv->getPluginLayouts(pluginId);
            StringArray slayouts;
            for (auto& l : layouts) {
                int chIn = getLayoutNumChannels(l, true);
                int chOut = getLayoutNumChannels(l, false);

                pluginChIn = jmax(pluginChIn, chIn);
                pluginChOut = jmax(pluginChOut, chOut);

                bool match = false;

                if (isFxChain) {
                    if (l.inputBuses == l.outputBuses /* same inputs and outputs */ ||
                        (l.inputBuses.size() == 2 /* main input bus and sidechain  */ &&
                         l.outputBuses.size() == 1 /* single main output bus */ &&
                         l.inputBuses[0] == l.outputBuses[0] /* main in and out buses are the same */)) {
                        // the layout should match the outs exactly
                        match = m_cfg.channelsOut == chOut;
                    }
                    if (chOut == 1) {
                        hasMono = true;
                    }
                } else {
                    match = plugin.isInstrument && m_cfg.channelsOut >= chOut;
                }

                if (match) {
                    slayouts.addIfNotAlreadyThere(LogTag::getStrWithLeadingZero(chOut) + ":" +
                                                  describeLayout(l, false, true, true));
                }
            }

            auto jlayouts = json::array();

            if (slayouts.isEmpty()) {
                jlayouts.push_back("Default");
            }

            if (hasMono && m_cfg.channelsOut > 1) {
                slayouts.add("01:Multi-Mono");
            }

            slayouts.sort(false);

            for (auto& l : slayouts) {
                auto parts = StringArray::fromTokens(l, ":", "");
                if (!jlayouts.contains(parts[1].toStdString())) {
                    jlayouts.push_back(parts[1].toStdString());
                }
            }

            jplug["layouts"] = jlayouts;

            bool match = m_noPluginListFilter;
            // exact match is fine
            match = (m_cfg.channelsIn == pluginChIn) || match;
            // hide plugins with no inputs if we have inputs
            match = (m_cfg.channelsIn > 0 && plugin.numInputChannels > 0) || match;
            // for instruments (no inputs) allow any plugin with the isInstrument flag
            match = (m_cfg.channelsIn == 0 && plugin.isInstrument) || match;

            if (match) {
                jlist.push_back(jplug);
            }
        }
    }

    pPLD(msg).setJson({{"plugins", jlist}});
    msg->send(m_cmdIn.get());
}

void Worker::handleMessage(std::shared_ptr<Message<GetScreenBounds>> /*msg*/) {
    traceScope();
    Message<ScreenBounds> res(this);
    if (auto proc = getApp()->getCurrentWindowProc(getThreadId())) {
        auto rect = proc->getScreenBounds();
        DATA(res)->x = rect.getX();
        DATA(res)->y = rect.getY();
        DATA(res)->w = rect.getWidth();
        DATA(res)->h = rect.getHeight();
    } else {
        logln("failed to get processor screen bounds: no active editor");
        DATA(res)->x = 0;
        DATA(res)->y = 0;
        DATA(res)->w = 0;
        DATA(res)->h = 0;
    }
    bool isPluginRuntime = false;
    if (auto srv = getApp()->getServer()) {
        isPluginRuntime = srv->getSandboxModeRuntime() == Server::SANDBOX_PLUGIN;
    }
    if (isPluginRuntime) {
        // We don't want to block for updating the bounds of a plugin UI in a plugin isolation sandbox, so the response
        // goes back on the "command out" channel.
        m_notifier.add([this, data = *DATA(res)](StreamingSocket* sock) {
            Message<ScreenBounds> msg(this);
            *DATA(msg) = data;
            msg.send(sock);
        });
    } else {
        res.send(m_cmdIn.get());
    }
}

void Worker::handleMessage(std::shared_ptr<Message<Clipboard>> msg) {
    traceScope();
    runOnMsgThreadAsync([str = pPLD(msg).getString()] { SystemClipboard::copyTextToClipboard(str); });
}

void Worker::handleMessage(std::shared_ptr<Message<SetMonoChannels>> msg) {
    traceScope();
    if (auto proc = m_audio->getProcessor(pDATA(msg)->idx)) {
        proc->setMonoChannels(pDATA(msg)->channels);
    }
}

void Worker::sendKeys(const std::vector<uint16_t>& keysToPress) {
    m_notifier.add([this, keysToPress](StreamingSocket* sock) {
        Message<Key> msg(this);
        PLD(msg).setData(reinterpret_cast<const char*>(keysToPress.data()),
                         static_cast<int>(keysToPress.size() * sizeof(uint16_t)));
        msg.send(sock);
    });
}

void Worker::sendClipboard(const String& val) {
    m_notifier.add([this, val](StreamingSocket* sock) {
        Message<Clipboard> msg(this);
        PLD(msg).setString(val);
        msg.send(sock);
    });
}

bool Worker::KeyWatcher::keyPressed(const KeyPress& kp, Component*) {
    std::vector<uint16_t> keysToPress;
    auto modkeys = kp.getModifiers();
    auto c = static_cast<char>(kp.getKeyCode());
    String key(CharPointer_UTF8(&c), 1);
    auto keyCode = getKeyCode(key.toUpperCase().toStdString());

    if (modkeys.isShiftDown()) {
        keysToPress.push_back(getKeyCode("Shift"));
    }
    if (modkeys.isCtrlDown()) {
        keysToPress.push_back(getKeyCode("Control"));
    }
    if (modkeys.isAltDown()) {
        keysToPress.push_back(getKeyCode("Option"));
    }
    if (modkeys.isCommandDown()) {
#if JUCE_MAC
        if (key.toUpperCase() == "Q") {
            // don't shut down the server
            return true;
        }
#endif
        keysToPress.push_back(getKeyCode("Command"));
    }
    if (kp.isKeyCurrentlyDown(KeyPress::escapeKey)) {
        keysToPress.push_back(getKeyCode("Escape"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::spaceKey)) {
        keysToPress.push_back(getKeyCode("Space"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::returnKey)) {
        keysToPress.push_back(getKeyCode("Return"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::tabKey)) {
        keysToPress.push_back(getKeyCode("Tab"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::deleteKey)) {
        keysToPress.push_back(getKeyCode("Delete"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::backspaceKey)) {
        keysToPress.push_back(getKeyCode("Backspace"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::upKey)) {
        keysToPress.push_back(getKeyCode("UpArrow"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::downKey)) {
        keysToPress.push_back(getKeyCode("DownArrow"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::leftKey)) {
        keysToPress.push_back(getKeyCode("LeftArrow"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::rightKey)) {
        keysToPress.push_back(getKeyCode("RightArrow"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::pageUpKey)) {
        keysToPress.push_back(getKeyCode("PageUp"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::pageDownKey)) {
        keysToPress.push_back(getKeyCode("PageDown"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::homeKey)) {
        keysToPress.push_back(getKeyCode("Home"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::endKey)) {
        keysToPress.push_back(getKeyCode("End"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F1Key)) {
        keysToPress.push_back(getKeyCode("F1"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F2Key)) {
        keysToPress.push_back(getKeyCode("F2"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F3Key)) {
        keysToPress.push_back(getKeyCode("F3"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F4Key)) {
        keysToPress.push_back(getKeyCode("F4"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F5Key)) {
        keysToPress.push_back(getKeyCode("F5"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F6Key)) {
        keysToPress.push_back(getKeyCode("F6"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F7Key)) {
        keysToPress.push_back(getKeyCode("F7"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F8Key)) {
        keysToPress.push_back(getKeyCode("F8"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F9Key)) {
        keysToPress.push_back(getKeyCode("F9"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F10Key)) {
        keysToPress.push_back(getKeyCode("F10"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F11Key)) {
        keysToPress.push_back(getKeyCode("F11"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F12Key)) {
        keysToPress.push_back(getKeyCode("F12"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F13Key)) {
        keysToPress.push_back(getKeyCode("F13"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F14Key)) {
        keysToPress.push_back(getKeyCode("F14"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F15Key)) {
        keysToPress.push_back(getKeyCode("F15"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F16Key)) {
        keysToPress.push_back(getKeyCode("F16"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F17Key)) {
        keysToPress.push_back(getKeyCode("F17"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F18Key)) {
        keysToPress.push_back(getKeyCode("F18"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::F19Key)) {
        keysToPress.push_back(getKeyCode("F19"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad0)) {
        keysToPress.push_back(getKeyCode("Numpad0"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad1)) {
        keysToPress.push_back(getKeyCode("Numpad1"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad2)) {
        keysToPress.push_back(getKeyCode("Numpad2"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad3)) {
        keysToPress.push_back(getKeyCode("Numpad3"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad4)) {
        keysToPress.push_back(getKeyCode("Numpad4"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad5)) {
        keysToPress.push_back(getKeyCode("Numpad5"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad6)) {
        keysToPress.push_back(getKeyCode("Numpad6"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad7)) {
        keysToPress.push_back(getKeyCode("Numpad7"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad8)) {
        keysToPress.push_back(getKeyCode("Numpad8"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPad9)) {
        keysToPress.push_back(getKeyCode("Numpad9"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadMultiply)) {
        keysToPress.push_back(getKeyCode("Numpad*"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadDelete)) {
        keysToPress.push_back(getKeyCode("NumpadClear"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadAdd)) {
        keysToPress.push_back(getKeyCode("Numpad+"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadSubtract)) {
        keysToPress.push_back(getKeyCode("Numpad-"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadEquals)) {
        keysToPress.push_back(getKeyCode("Numpad="));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadDivide)) {
        keysToPress.push_back(getKeyCode("Numpad/"));
    } else if (kp.isKeyCurrentlyDown(KeyPress::numberPadDecimalPoint)) {
        keysToPress.push_back(getKeyCode("Numpad."));
    } else {
        if (NOKEY != keyCode) {
            keysToPress.push_back(keyCode);
        }
    }
    worker->sendKeys(keysToPress);

    return true;
}

void Worker::sendParamValueChange(int idx, int channel, int paramIdx, float val) {
    m_notifier.addParamValue(idx, channel, paramIdx, val);
}

void Worker::sendParamGestureChange(int idx, int channel, int paramIdx, bool guestureIsStarting) {
    m_notifier.addParamGesture(idx, channel, paramIdx, guestureIsStarting);
}

void Worker::sendStatusChange(int idx, bool ok, const String& err) {
    logln("sending plugin status (index=" << idx << ", ok=" << (int)ok << ", err=" << err << ")");
    m_notifier.add([this, idx, ok, e = err.toStdString()](StreamingSocket* sock) {
        Message<PluginStatus> msg(this);
        PLD(msg).setJson({{"idx", idx}, {"ok", ok}, {"err", e}});
        msg.send(sock);
    });
}

void Worker::sendHideEditor(int idx) {
    logln("sending hide editor (index=" << idx << ")");
    m_notifier.add([this, idx](StreamingSocket* sock) {
        Message<HidePlugin> msg(this);
        PLD(msg).setNumber(idx);
        msg.send(sock);
    });
}

void Worker::sendError(const String& error) {
    m_notifier.add([this, error](StreamingSocket* sock) {
        Message<ServerError> msg(this);
        PLD(msg).setString(error);
        msg.send(sock);
    });
}

void Worker::Notifier::run() {
    while (!threadShouldExit()) {
        Item item;
        float value = 0.0f;
        {
            std::unique_lock<std::mutex> lock(m_mtx);
            m_cv.wait(lock, [this] { return !m_items.empty() || threadShouldExit(); });
            if (threadShouldExit()) {
                break;
            }
        }
        // Wait until the client reads. A message must not be sent partly.
        auto* sock = m_worker.m_cmdOut.get();
        if (nullptr == sock || !sock->isConnected()) {
            std::lock_guard<std::mutex> lock(m_mtx);
            m_items.clear();
            m_values.clear();
            continue;
        }
        auto ready = sock->waitUntilReady(false, 100);
        if (ready < 0) {
            Thread::sleep(10);
        }
        if (ready <= 0) {
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (m_items.empty()) {
                continue;
            }
            item = std::move(m_items.front());
            m_items.pop_front();
            if (nullptr != item.value) {
                value = *item.value;
                m_values.erase(item.key);
            }
        }
        if (nullptr != item.value) {
            Message<ParameterValue> msg(&m_worker);
            DATA(msg)->idx = std::get<0>(item.key);
            DATA(msg)->channel = std::get<1>(item.key);
            DATA(msg)->paramIdx = std::get<2>(item.key);
            DATA(msg)->value = value;
            msg.send(sock);
        } else {
            item.fn(sock);
        }
    }
}

void Worker::Notifier::stop() {
    signalThreadShouldExit();
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_cv.notify_all();
    }
    waitForThreadToExit(-1);
}

void Worker::Notifier::push(Item&& item) {
    if (m_items.size() >= MAX_ITEMS) {
        return;
    }
    m_items.push_back(std::move(item));
    m_cv.notify_one();
}

void Worker::Notifier::add(std::function<void(StreamingSocket*)> fn) {
    std::lock_guard<std::mutex> lock(m_mtx);
    push({std::move(fn), {}, nullptr});
}

void Worker::Notifier::addParamValue(int idx, int channel, int paramIdx, float val) {
    ParamKey key{idx, channel, paramIdx};
    std::lock_guard<std::mutex> lock(m_mtx);
    auto it = m_values.find(key);
    if (it != m_values.end()) {
        if (auto v = it->second.lock()) {
            *v = val;
            return;
        }
    }
    auto v = std::make_shared<float>(val);
    m_values[key] = v;
    push({nullptr, key, v});
}

void Worker::Notifier::addParamGesture(int idx, int channel, int paramIdx, bool isStarting) {
    std::lock_guard<std::mutex> lock(m_mtx);
    // keep the order: a value that comes after this has to be sent after this
    m_values.erase({idx, channel, paramIdx});
    push({[this, idx, channel, paramIdx, isStarting](StreamingSocket* sock) {
              Message<ParameterGesture> msg(&m_worker);
              DATA(msg)->idx = idx;
              DATA(msg)->channel = channel;
              DATA(msg)->paramIdx = paramIdx;
              DATA(msg)->gestureIsStarting = isStarting;
              msg.send(sock);
          },
          {},
          nullptr});
}

}  // namespace e47
