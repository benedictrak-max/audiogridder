/*
 * Copyright (c) 2020 Andreas Pohl
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 *
 * Author: Andreas Pohl
 */

#ifndef Client_hpp
#define Client_hpp

#include <JuceHeader.h>

#include "Message.hpp"
#include "ServerPlugin.hpp"
#include "Defaults.hpp"
#include "Utils.hpp"
#include "Metrics.hpp"
#include "ImageReader.hpp"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wzero-as-null-pointer-constant", "-Wsign-conversion", "-Wshadow")
#include <boost/lockfree/spsc_queue.hpp>
JUCE_END_IGNORE_WARNINGS_GCC_LIKE

#include <memory>

namespace e47 {

class PluginProcessor;

template <typename T>
class AudioStreamer;

class Client : public Thread, public LogTag, public MouseListener, public KeyListener {
  public:
    static std::atomic_uint32_t count;

    Client(PluginProcessor* processor);
    ~Client() override;

    struct Parameter {
        int idx = -1;
        String name;
        float defaultValue = 0.0f;
        AudioProcessorParameter::Category category = AudioProcessorParameter::genericParameter;
        String label;
        int numSteps = 0x7fffffff;
        bool isBoolean = false;
        bool isDiscrete = false;
        bool isMeta = false;
        bool isOrientInv = false;
        StringArray allValues;

        int automationSlot = -1;
        float currentValue = 0.0f;

        NormalisableRange<double> range;

        static Parameter fromJson(const json& j) {
            Parameter p;
            p.idx = j["idx"].get<int>();
            p.name = j["name"].get<std::string>();
            p.defaultValue = j["defaultValue"].get<float>();
            p.category = j["category"].get<AudioProcessorParameter::Category>();
            p.label = j["label"].get<std::string>();
            p.numSteps = j["numSteps"].get<int>();
            p.isBoolean = j["isBoolean"].get<bool>();
            p.isDiscrete = j["isDiscrete"].get<bool>();
            p.isMeta = j["isMeta"].get<bool>();
            p.isOrientInv = j["isOrientInv"].get<bool>();
            String val;
            if (j.find("minValue") != j.end()) {
                val = j["minValue"].get<std::string>();
                if (val.containsOnly("0123456789-.")) {
                    p.range.start = val.getFloatValue();
                }
            }
            if (j.find("maxValue") != j.end()) {
                val = j["maxValue"].get<std::string>();
                if (val.containsOnly("0123456789-.")) {
                    p.range.end = val.getFloatValue();
                }
            }
            if (p.range.start >= p.range.end) {
                p.range.start = 0.0;
                p.range.end = 1.0;
            }
            if (j.find("allValues") != j.end()) {
                for (auto& s : j["allValues"]) {
                    p.allValues.add(s.get<std::string>());
                }
            }
            if (p.allValues.size() > 2) {
                p.range.start = 0.0f;
                p.range.end = p.allValues.size() - 1;
                p.range.interval = 1.0 / p.allValues.size();
            } else if (p.isDiscrete) {
                p.range.interval = 1.0 / p.numSteps;
                if (p.numSteps == 2) {
                    p.isBoolean = true;
                }
            }
            if (j.find("automationSlot") != j.end()) {
                p.automationSlot = j["automationSlot"].get<int>();
            }
            if (j.find("currentValue") != j.end()) {
                p.currentValue = j["currentValue"].get<float>();
            } else {
                p.currentValue = p.defaultValue;
            }
            return p;
        }

        json toJson() const {
            json j = {{"idx", idx},
                      {"name", name.toStdString()},
                      {"defaultValue", defaultValue},
                      {"currentValue", currentValue},
                      {"category", category},
                      {"label", label.toStdString()},
                      {"numSteps", numSteps},
                      {"isBoolean", isBoolean},
                      {"isDiscrete", isDiscrete},
                      {"isMeta", isMeta},
                      {"isOrientInv", isOrientInv},
                      {"minValue", String(range.start).toStdString()},
                      {"maxValue", String(range.end).toStdString()},
                      {"automationSlot", automationSlot}};
            j["allValues"] = json::array();
            for (auto& s : allValues) {
                j["allValues"].push_back(s.toStdString());
            }
            return j;
        }

        float getValue() const { return (float)range.convertFrom0to1(currentValue); }

        void setValue(float val) { currentValue = (float)range.convertTo0to1(val); }
    };

    using ParameterList = std::vector<Parameter>;
    using ParameterByChannelList = std::vector<ParameterList>;

    std::atomic_int NUM_OF_BUFFERS{Defaults::DEFAULT_NUM_OF_BUFFERS};
    std::atomic_int LOAD_PLUGIN_TIMEOUT{Defaults::DEFAULT_LOAD_PLUGIN_TIMEOUT};

    // Don't send smaller chunks of samples than the blocksize reported by the DAW
    std::atomic_bool FIXED_OUTBOUND_BUFFER{true};

    // Calculates the read timeout based on the blocksize and sample rate to make sure the plugin responds fast enough
    // for processing the audio in realtime, even if it has to drop samples
    std::atomic_bool LIVE_MODE{false};

    void run() override;

    void setServer(const ServerInfo& srv);
    ServerInfo getServer();
    bool isServerLocalMode() const { return m_srvLocalMode; }
    bool isSkipSilent() const { return m_skipSilent; }
    int getChannelsIn() const { return m_channelsIn; }
    int getChannelsOut() const { return m_channelsOut; }
    int getChannelsSC() const { return m_channelsSC; }
    int getNumActiveChannels() const;
    double getSampleRate() const { return m_sampleRate; }
    int getSamplesPerBlock() const { return m_samplesPerBlock; }
    bool isUsingDoublePrecission() const { return m_doublePrecission; }
    int getLatencySamples() const { return m_latency + NUM_OF_BUFFERS * m_samplesPerBlock + m_latencyManual; }
    void setLatencySamplesManual(int s) { m_latencyManual = s; }
    int getLatencySamplesManual() { return m_latencyManual; }

    inline bool isFx() const noexcept {
#if !JucePlugin_IsSynth && !JucePlugin_IsMidiEffect
        return true;
#else
        return false;
#endif
    }

    void setLatency(int i) { m_latency = i; }

    bool isReady(int timeout = 1000);
    bool isReadyLockFree();
    // Connected and all plugins of the chain are loaded on the server (or failed to). Until then the client thread is
    // busy with loading and other threads should neither wait for it nor ask the server for anything.
    bool isSynced() { return isReadyLockFree() && m_synced; }
    // While the client thread loads the plugins (this can take minutes, if a server starts many of them at once) it holds
    // the client lock. Everybody else has to stay away from the connection, or the UI of the DAW would hang.
    bool canUseConnection() {
        return isReadyLockFree() && (m_synced || Thread::getCurrentThreadId() == getThreadId());
    }
    void init(int channelsIn, int channelsOut, int channelsSC, double rate, int samplesPerBlock, bool doublePrecission);

    void reconnect() {
        m_reconnectRequested = true;
        m_needsReconnect = true;
    }
    // Returns true once after the server was not reachable
    bool serverWasGone() { return m_serverWasGone.exchange(false); }
    uint32 getLastReadyTime() const { return m_lastReadyTime; }
    void unloadFromServer();  // Tell the server not to keep our plugins
    void close();

    template <typename T>
    std::shared_ptr<AudioStreamer<T>> getStreamer();

    const auto& getPlugins() const { return m_plugins; }
    Image getPluginScreen();  // create copy
    void setPluginScreen(std::shared_ptr<Image> img, int w, int h);

    using ScreenUpdateCallback = std::function<void(std::shared_ptr<Image>, int, int)>;
    void setPluginScreenUpdateCallback(ScreenUpdateCallback fn);

    using OnConnectCallback = std::function<void()>;
    void setOnConnectCallback(OnConnectCallback fn);

    using OnCloseCallback = std::function<void()>;
    void setOnCloseCallback(OnCloseCallback fn);

    bool addPlugin(String id, StringArray& presets, ParameterByChannelList& params, bool& hasEditor, bool& scDisabled,
                   const String& settings, const String& layout, uint64 monoChannels, String& err,
                   bool keepState = false);
    void delPlugin(int idx);
    void editPlugin(int idx, int channel, int x, int y);
    void hidePlugin();
    // Returns an empty string on errors or if the settings on the server are still knownSettings
    String getPluginSettings(int idx, const String& knownSettings = {});
    void setPluginSettings(int idx, String settings);
    void bypassPlugin(int idx);
    void unbypassPlugin(int idx);
    void exchangePlugins(int idxA, int idxB);
    Array<ServerPlugin> getRecents();
    void setPreset(int idx, int channel, int preset);

    void setMonoChannels(int idx, uint64 channels);

    float getParameterValue(int idx, int channel, int paramIdx);
    void setParameterValue(int idx, int channel, int paramIdx, float val);

    struct ParameterResult {
        int idx;
        int channel;
        float value;
    };

    Array<ParameterResult> getAllParameterValues(int idx, int count);

    void updateScreenCaptureArea(int val);

    void rescan(bool wipe = false);
    void restart();

    bool updatePluginList(bool sendRequest = false);

    // Wait for the server to answer while it loads a plugin. Gives up if the connection is gone, the user wants to
    // reconnect or the timeout is reached.
    bool waitForLoadResult(uint32 timeoutMilliseconds, MessageHelper::Error* e);

    void updateCPULoad();
    float getCPULoad() const { return m_srvLoad; }

    // MouseListener
    void mouseMove(const MouseEvent& event) override;
    void mouseEnter(const MouseEvent& event) override;
    void mouseExit(const MouseEvent& /* event */) override {}
    void mouseDown(const MouseEvent& event) override;
    void mouseDrag(const MouseEvent& event) override;
    void mouseUp(const MouseEvent& event) override;
    void mouseDoubleClick(const MouseEvent& event) override;
    void mouseWheelMove(const MouseEvent& event, const MouseWheelDetails& wheel) override;

    void sendMouseEvent(MouseEvType ev, Point<float> p, bool isShiftDown, bool isCtrlDown, bool isAltDown,
                        const MouseWheelDetails* wheel = nullptr);

    // KeyListener
    bool keyPressed(const KeyPress& kp, Component* originatingComponent) override;

    void setLoadedPluginsString(const String& s) { m_loadedPluginsString = s; }
    String getLoadedPluginsString() const { return m_loadedPluginsString; }

    void setError() { m_error = true; }

  private:
    friend AudioStreamer<float>;
    friend AudioStreamer<double>;

    PluginProcessor* m_processor;
    String m_loadedPluginsString;
    std::mutex m_srvMtx;
    ServerInfo m_srvInfo;
    float m_srvLoad = 0.0f;
    bool m_srvLocalMode = false;
    std::atomic_bool m_askSettings{false};  // the server asks for the settings of a plugin if it needs them
    std::atomic_bool m_skipSilent{false};  // the server does not send silent channels
    int m_srvLoadLastUpdated = 0;
    std::atomic_bool m_needsReconnect{false};
    std::mutex m_audioCfgMtx;  // the parameters below up to m_samplesPerBlock
    double m_sampleRate = 0;
    bool m_doublePrecission = false;

    std::atomic_int m_channelsIn{0};
    std::atomic_int m_channelsOut{0};
    std::atomic_int m_channelsSC{0};
    std::atomic_int m_samplesPerBlock{0};
    std::atomic_int m_latency{0};
    std::atomic_int m_latencyManual{0};

    std::atomic_bool m_ready{false};
    std::atomic_bool m_synced{false};
    std::atomic_bool m_reconnectRequested{false};
    std::atomic_bool m_serverWasGone{false};
    std::atomic_bool m_error{false};
    std::atomic<uint32> m_lastReadyTime{0};

    enum LockID {
        NOLOCK = 0,
        SETPLUGINSCREENUPDATECALLBACK,
        SETONCONNECTCALLBACK,
        SETONCLOSECALLBACK,
        QUIT,
        INIT1,
        INIT2,
        CLOSE,
        ADDPLUGIN,
        DELPLUGIN,
        EDITPLUGIN,
        HIDEPLUGIN,
        GETPLUGINSETTINGS,
        SETPLUGINSETTINGS,
        BYPASSPLUGIN,
        UNBYPASSPLUGIN,
        EXCHANGEPLUGINS,
        GETRECENTS,
        SETPRESET,
        GETPARAMETERVALUE,
        SETPARAMETERVALUE,
        GETALLPARAMETERVALUES,
        SENDMOUSEEVENT,
        KEYPRESSED,
        UPDATESCREENCAPTUREAREA,
        RESCAN,
        RESTART,
        UPDATECPULOAD1,
        UPDATECPULOAD2,
        GETLOADEDPLUGINSSTRING,
        UPDATEPLUGINLIST,
        SETMONOCHANNELS
    };

    struct LockByID : public LogTagDelegate {
        Client& client;
        LockID lockid;
        bool locked = false;

        LockByID(Client& c, LockID id, bool enforce = true) : client(c), lockid(id) {
            setLogTagSource(&client);
            traceScope();
            traceln("id=" << (int)id << " enforce=" << (int)enforce);
            if (enforce) {
                lock();
                locked = true;
                traceln("locked");
            } else {
                if (tryLock()) {
                    locked = true;
                    traceln("locked");
                } else {
                    traceln("lock failed, lock aquired by id " << client.m_clientMtxId);
                }
            }
        }

        ~LockByID() {
            traceScope();
            if (locked) {
                unlock();
                traceln("unlocked id " << lockid);
            }
        }

        inline void lock() {
            client.m_clientMtx.lock();
            client.m_clientMtxId = lockid;
        }

        inline bool tryLock() {
            if (client.m_clientMtx.try_lock()) {
                client.m_clientMtxId = lockid;
                return true;
            }
            return false;
        }

        inline void unlock() {
            client.m_clientMtxId = NOLOCK;
            client.m_clientMtx.unlock();
        }
    };

    std::mutex m_clientMtx;
    LockID m_clientMtxId = NOLOCK;

    std::unique_ptr<StreamingSocket> m_cmdOut;
    std::unique_ptr<StreamingSocket> m_cmdIn;
    std::unique_ptr<StreamingSocket> m_screenSocket;
    std::vector<ServerPlugin> m_plugins;

    MessageFactory m_msgFactory;

    class ScreenReceiver : public Thread, public LogTagDelegate {
      public:
        ScreenReceiver(Client* clnt, StreamingSocket* sock) : Thread("ScreenWorker"), m_client(clnt), m_socket(sock) {
            setLogTagSource(clnt);
            traceScope();
            m_imgReader.setLogTagSource(clnt);
        }

        ~ScreenReceiver() {
            traceScope();
            signalThreadShouldExit();
            waitForThreadAndLog(m_client, this, 1000);
        }

        void run();

      private:
        Client* m_client;
        StreamingSocket* m_socket;
        std::shared_ptr<Image> m_image;
        ImageReader m_imgReader;
    };

    std::unique_ptr<ScreenReceiver> m_screenWorker;
    std::shared_ptr<Image> m_pluginScreen;
    ScreenUpdateCallback m_pluginScreenUpdateCallback;
    std::mutex m_pluginScreenMtx;

    OnConnectCallback m_onConnectCallback;
    OnCloseCallback m_onCloseCallback;

    void quit();
    void init();

    StreamingSocket* accept(StreamingSocket& sock) const;

    std::mutex m_audioMtx;
    std::shared_ptr<AudioStreamer<float>> m_audioStreamerF;
    std::shared_ptr<AudioStreamer<double>> m_audioStreamerD;

    bool audioConnectionOk();

    void handleMessage(std::shared_ptr<Message<Key>> msg);
    void handleMessage(std::shared_ptr<Message<Clipboard>> msg);
    void handleMessage(std::shared_ptr<Message<ParameterValue>> msg);
    void handleMessage(std::shared_ptr<Message<ParameterGesture>> msg);
    void handleMessage(std::shared_ptr<Message<PluginStatus>> msg);
    void handleMessage(std::shared_ptr<Message<HidePlugin>> msg);
    void handleMessage(std::shared_ptr<Message<ServerError>> msg);

    ENABLE_ASYNC_FUNCTORS();
};

}  // namespace e47

#endif /* Client_hpp */
