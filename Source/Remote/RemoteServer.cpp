#include "RemoteServer.h"
#include "RemoteData.h"
#include <algorithm>
#include <array>
#include <cstring>

#if ! JUCE_WINDOWS
#include <sys/socket.h>
#endif

// Anyone on the network can connect, so every size and wait has a limit
static constexpr size_t maxHeaderBytes = 8192, maxMessageBytes = 4096, maxUnsentBytes = 1024 * 1024;
static constexpr size_t maxConnections = 16;
static constexpr juce::uint32 maxSilenceMs = 12000; // The app sends something every 3 seconds

RemoteServer::RemoteServer() : juce::Thread("MyAmpSim remote control") {}

RemoteServer::~RemoteServer() { stop(); }

bool RemoteServer::start()
{
    if (port != 0) return true;

    for (int candidate = firstPort; candidate < firstPort + numPorts; ++candidate) {
        listener = std::make_unique<juce::StreamingSocket>();
        searchSocket = std::make_unique<juce::DatagramSocket>();
        if (listener->createListener(candidate) && searchSocket->bindToPort(candidate)) {
            port = candidate;
            startThread(juce::Thread::Priority::low);
            return true;
        }
    }
    listener.reset();
    searchSocket.reset();
    return false;
}

void RemoteServer::stop()
{
    if (port == 0) return;
    signalThreadShouldExit();
    notify();
    if (!waitForThreadToExit(1000)) listener->close(); // Wakes it up if it is stuck accepting a phone that left
    stopThread(4000);

    connections.clear();
    listener.reset();
    searchSocket.reset();
    outgoing.clear();
    port = 0;
}

void RemoteServer::send(int client, const juce::String& text)
{
    if (port == 0) return;
    {
        const juce::ScopedLock lock(outgoingLock);
        outgoing.push_back({ client, text, false });
    }
    notify();
}

void RemoteServer::disconnect(int client)
{
    const juce::ScopedLock lock(outgoingLock);
    outgoing.push_back({ client, {}, true });
}

void RemoteServer::run()
{
    while (!threadShouldExit()) {
        acceptConnections();
        answerSearches();
        takeOutgoing();

        for (size_t i = connections.size(); i-- > 0;) {
            if (service(*connections[i])) continue;
            const int id = connections[i]->id;
            const bool wasClient = connections[i]->isWebSocket;
            connections.erase(connections.begin() + (std::ptrdiff_t)i);
            if (wasClient) onDisconnect(id);
        }

        wait(connections.empty() ? 50 : 8);
    }
}

void RemoteServer::acceptConnections()
{
    if (listener->waitUntilReady(true, 0) != 1) return;
    std::unique_ptr<juce::StreamingSocket> socket(listener->waitForNextConnection());
    if (socket == nullptr || connections.size() >= maxConnections) return;

#if JUCE_MAC
    const int on = 1; // Writing to a phone that just left must not end the program
    setsockopt(socket->getRawSocketHandle(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif

    auto connection = std::make_unique<Connection>();
    connection->id = nextClient++;
    connection->socket = std::move(socket);
    connection->lastHeard = juce::Time::getMillisecondCounter();
    connections.push_back(std::move(connection));
}

void RemoteServer::answerSearches()
{
    if (searchSocket->waitUntilReady(true, 0) != 1) return;

    char question[64];
    juce::String sender;
    int senderPort = 0;
    const int size = searchSocket->read(question, sizeof(question), false, sender, senderPort);
    if (size <= 0 || juce::String::fromUTF8(question, size) != "MyAmpSim?") return;

    const auto answer = "MyAmpSim!" + juce::SystemStats::getComputerName();
    searchSocket->write(sender, senderPort, answer.toRawUTF8(), (int)answer.getNumBytesAsUTF8());
}

void RemoteServer::takeOutgoing()
{
    std::vector<Outgoing> messages;
    {
        const juce::ScopedLock lock(outgoingLock);
        messages.swap(outgoing);
    }
    for (auto& message : messages)
        for (auto& c : connections) {
            if (c->id != message.client || !c->isWebSocket || c->closeWhenSent) continue;
            if (message.disconnect) {
                queueFrame(*c, 8, nullptr, 0);
                c->closeWhenSent = true;
            }
            else queueFrame(*c, 1, message.text.toRawUTF8(), message.text.getNumBytesAsUTF8());
        }
}

bool RemoteServer::service(Connection& c)
{
    if (juce::Time::getMillisecondCounter() - c.lastHeard > maxSilenceMs) return false;
    if (!c.closeWhenSent) {
        if (!readFrom(c)) return false;
        if (!(c.isWebSocket ? handleFrames(c) : handleHttp(c))) return false;
    }
    if (!writeTo(c)) return false;
    return !(c.closeWhenSent && c.toSend.empty());
}

bool RemoteServer::readFrom(Connection& c)
{
    const int ready = c.socket->waitUntilReady(true, 0);
    if (ready == 0) return true;
    if (ready < 0) return false;

    char buffer[4096];
    const int size = c.socket->read(buffer, sizeof(buffer), false);
    if (size <= 0) return false; // The other side hung up
    c.received.insert(c.received.end(), buffer, buffer + size);
    c.lastHeard = juce::Time::getMillisecondCounter();
    return c.received.size() <= maxHeaderBytes + sizeof(buffer);
}

bool RemoteServer::writeTo(Connection& c)
{
    if (c.toSend.size() > maxUnsentBytes) return false;

    while (!c.toSend.empty()) {
        const int ready = c.socket->waitUntilReady(false, 0);
        if (ready <= 0) return ready == 0; // Its buffer is full, so try again on the next round

        const int size = (int)juce::jmin(c.toSend.size(), (size_t)16384);
#if JUCE_LINUX
        const int sent = (int)::send(c.socket->getRawSocketHandle(), c.toSend.data(), (size_t)size, MSG_NOSIGNAL);
#else
        const int sent = c.socket->write(c.toSend.data(), size);
#endif
        if (sent <= 0) return false;
        c.toSend.erase(c.toSend.begin(), c.toSend.begin() + sent);
    }
    return true;
}

// --- THE PAGE, OVER HTTP ---

static juce::String getHeader(const juce::StringArray& lines, const juce::String& name)
{
    for (auto& line : lines)
        if (line.startsWithIgnoreCase(name + ":")) return line.fromFirstOccurrenceOf(":", false, false).trim();
    return {};
}

bool RemoteServer::handleHttp(Connection& c)
{
    static const char ending[] = { '\r', '\n', '\r', '\n' };
    const auto end = std::search(c.received.begin(), c.received.end(), std::begin(ending), std::end(ending));
    if (end == c.received.end()) return c.received.size() < maxHeaderBytes;

    const auto lines = juce::StringArray::fromLines(juce::String::fromUTF8(c.received.data(), (int)(end - c.received.begin())));
    c.received.erase(c.received.begin(), end + 4);

    const auto refuse = [&c](const char* status) {
        queueReply(c, status, "text/plain", status, std::strlen(status));
        return true;
    };

    // Other websites must not reach the program through your browser. They would arrive with a name instead of an address.
    const auto host = getHeader(lines, "Host");
    const auto hostName = host.upToFirstOccurrenceOf(":", false, false);
    if (hostName != "localhost" && !(hostName.isNotEmpty() && hostName.containsOnly("0123456789."))) return refuse("403 Forbidden");

    const auto request = juce::StringArray::fromTokens(lines[0], " ", {});
    if (request.size() != 3 || request[0] != "GET") return refuse("405 Method Not Allowed");
    const auto path = request[1].upToFirstOccurrenceOf("?", false, false);

    if (path == "/ws") {
        const auto key = getHeader(lines, "Sec-WebSocket-Key");
        const auto origin = getHeader(lines, "Origin");
        if (key.isEmpty() || !getHeader(lines, "Upgrade").equalsIgnoreCase("websocket")) return refuse("400 Bad Request");
        if (origin.isNotEmpty() && origin != "http://" + host) return refuse("403 Forbidden");

        const auto reply = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + acceptKey(key) + "\r\n\r\n";
        c.toSend.insert(c.toSend.end(), reply.toRawUTF8(), reply.toRawUTF8() + reply.getNumBytesAsUTF8());
        c.isWebSocket = true;
        return handleFrames(c);
    }

    struct Page { const char* path; const char* type; const char* data; int size; };
    const Page pages[] = {
        { "/", "text/html; charset=utf-8", RemoteData::index_html, RemoteData::index_htmlSize },
        { "/app.js", "text/javascript; charset=utf-8", RemoteData::app_js, RemoteData::app_jsSize },
        { "/style.css", "text/css; charset=utf-8", RemoteData::style_css, RemoteData::style_cssSize }
    };
    for (auto& page : pages)
        if (path == page.path) {
            queueReply(c, "200 OK", page.type, page.data, (size_t)page.size);
            return true;
        }
    return refuse("404 Not Found");
}

void RemoteServer::queueReply(Connection& c, const juce::String& status, const juce::String& type, const void* data, size_t size)
{
    const auto header = "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + juce::String((juce::int64)size)
        + "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
        "Content-Security-Policy: default-src 'self'; connect-src 'self' ws:; img-src 'self' data:\r\n\r\n";
    c.toSend.insert(c.toSend.end(), header.toRawUTF8(), header.toRawUTF8() + header.getNumBytesAsUTF8());
    const auto* bytes = static_cast<const char*>(data);
    c.toSend.insert(c.toSend.end(), bytes, bytes + size);
    c.closeWhenSent = true;
}

// --- MESSAGES, OVER A WEBSOCKET (RFC 6455) ---

bool RemoteServer::handleFrames(Connection& c)
{
    for (;;) {
        const auto& in = c.received;
        if (in.size() < 6) return true; // Not complete yet
        const auto byte = [&in](size_t i) { return (juce::uint8)in[i]; };

        const bool isWhole = (byte(0) & 0xf0) == 0x80, isMasked = (byte(1) & 0x80) != 0;
        if (!isWhole || !isMasked) return false; // Browsers never split messages this short, and always mask them

        size_t size = byte(1) & 0x7f, start = 2;
        if (size == 127) return false; // Says that 64 kB or more is coming
        if (size == 126) {
            size = ((size_t)byte(2) << 8) | byte(3);
            start = 4;
        }
        if (size > maxMessageBytes) return false;
        if (in.size() < start + 4 + size) return true;

        std::vector<char> text(size);
        for (size_t i = 0; i < size; ++i) text[i] = (char)(byte(start + 4 + i) ^ byte(start + i % 4));
        const int opcode = byte(0) & 0x0f;
        c.received.erase(c.received.begin(), c.received.begin() + (std::ptrdiff_t)(start + 4 + size));

        if (opcode == 1) onMessage(c.id, juce::String::fromUTF8(text.data(), (int)size));
        else if (opcode == 9) queueFrame(c, 10, text.data(), size); // Ping
        else if (opcode != 10) return false; // Goodbye, or something we never asked for
    }
}

void RemoteServer::queueFrame(Connection& c, int opcode, const void* data, size_t size)
{
    auto& out = c.toSend;
    out.push_back((char)(0x80 | opcode));
    if (size < 126) out.push_back((char)size);
    else {
        const int numBytes = size < 65536 ? 2 : 8;
        out.push_back((char)(numBytes == 2 ? 126 : 127));
        for (int i = numBytes; --i >= 0;) out.push_back((char)(((juce::uint64)size >> (8 * i)) & 0xff));
    }
    const auto* bytes = static_cast<const char*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

// The handshake requires SHA-1, which JUCE does not have. It is not used to keep anything secret.
static std::array<juce::uint8, 20> sha1(const juce::String& text)
{
    std::vector<juce::uint8> data(text.toRawUTF8(), text.toRawUTF8() + text.getNumBytesAsUTF8());
    const auto numBits = (juce::uint64)data.size() * 8;
    data.push_back(0x80);
    while (data.size() % 64 != 56) data.push_back(0);
    for (int i = 8; --i >= 0;) data.push_back((juce::uint8)(numBits >> (8 * i)));

    const auto rotate = [](juce::uint32 x, int n) { return (x << n) | (x >> (32 - n)); };
    juce::uint32 h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };
    for (size_t block = 0; block < data.size(); block += 64) {
        juce::uint32 w[80];
        for (size_t i = 0; i < 16; ++i) w[i] = juce::ByteOrder::bigEndianInt(&data[block + i * 4]);
        for (size_t i = 16; i < 80; ++i) w[i] = rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

        auto a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            const auto f = i < 20 ? ((b & c) | (~b & d)) + 0x5a827999
                : i < 40 ? (b ^ c ^ d) + 0x6ed9eba1
                : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdc
                : (b ^ c ^ d) + 0xca62c1d6;
            const auto next = rotate(a, 5) + f + e + w[i];
            e = d; d = c; c = rotate(b, 30); b = a; a = next;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }

    std::array<juce::uint8, 20> result;
    for (size_t i = 0; i < 20; ++i) result[i] = (juce::uint8)(h[i / 4] >> (24 - 8 * (i % 4)));
    return result;
}

juce::String RemoteServer::acceptKey(const juce::String& clientKey)
{
    const auto hash = sha1(clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return juce::Base64::toBase64(hash.data(), hash.size());
}
