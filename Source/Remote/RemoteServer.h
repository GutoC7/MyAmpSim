#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

// REMOTE SERVER (network only, it knows nothing about pedals)
// Serves the control page to a phone and then exchanges short text messages with it over a WebSocket.
// Everything runs on one background thread that never waits for a slow phone. The audio thread is not involved.
class RemoteServer : private juce::Thread
{
public:
    RemoteServer();
    ~RemoteServer() override;

    // The app looks for the program on all of these, so several plugin windows can be controlled at once
    static constexpr int firstPort = 51800, numPorts = 4;

    // Returns false if every port is taken
    bool start();
    void stop();
    int getPort() const { return port; } // 0 when it is off

    // Call these from the same thread as start() and stop()
    void send(int client, const juce::String& text);
    void disconnect(int client);

    // Both are called on the network thread, so set them before start() and keep them short
    std::function<void(int client, const juce::String& text)> onMessage;
    std::function<void(int client)> onDisconnect;

    // The answer to a WebSocket handshake
    static juce::String acceptKey(const juce::String& clientKey);

private:
    struct Connection
    {
        int id = 0;
        std::unique_ptr<juce::StreamingSocket> socket;
        std::vector<char> received, toSend;
        bool isWebSocket = false;
        bool closeWhenSent = false;
        juce::uint32 lastHeard = 0;
    };

    struct Outgoing
    {
        int client;
        juce::String text;
        bool disconnect;
    };

    void run() override;
    void acceptConnections();
    void answerSearches();
    void takeOutgoing();

    // These return false when the connection has to be closed
    bool service(Connection& c);
    bool readFrom(Connection& c);
    bool writeTo(Connection& c);
    bool handleHttp(Connection& c);
    bool handleFrames(Connection& c);

    static void queueFrame(Connection& c, int opcode, const void* data, size_t size);
    static void queueReply(Connection& c, const juce::String& status, const juce::String& type, const void* data, size_t size);

    std::unique_ptr<juce::StreamingSocket> listener;
    std::unique_ptr<juce::DatagramSocket> searchSocket;
    std::vector<std::unique_ptr<Connection>> connections; // Only used by the network thread
    int nextClient = 1;
    int port = 0;

    juce::CriticalSection outgoingLock;
    std::vector<Outgoing> outgoing;

    JUCE_DECLARE_NON_COPYABLE(RemoteServer)
};
