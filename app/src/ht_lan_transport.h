#pragma once
// LAN play transport: session discovery on the local network.
//
// The game only knows Xbox LIVE. ht_lan_xam.cpp answers its LIVE calls (sessions,
// XNet addresses, QoS) from this layer instead, so players on one network find each
// other without any server. This file has no SDK dependency, so the protocol and its
// validation are tested on their own (tools/test/native/lan_transport.cpp).
//
// Protocol: small UDP datagrams on one port (ht_lan_port, default 36000).
//   QUERY     a player searching for games; hosts answer with ANNOUNCE.
//   ANNOUNCE  a hosted session; also broadcast every second while it is open.
//   LEAVE     the host closed the session.
//   JOIN      a player asks a game to let it in, with the lobby's code if there is one.
//   ANSWER    whether it may; only then its game packets are taken (see Gate).
// Every datagram starts with a fixed header (magic "HTLN", version, type, title id,
// payload length, LAN rules) and is checked field by field before use. Any address may
// ask, so no answer is larger than the question.
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ht::lan {

// --- Addresses ---------------------------------------------------------------
// All IPv4 addresses in this API are host byte order.

// 10/8, 172.16/12, 192.168/16, 169.254/16 (link-local) and 127/8 (same machine).
bool IsPrivateAddress(uint32_t ip);
std::string AddressToString(uint32_t ip);
// Parses dotted IPv4; returns nullopt for anything else.
std::optional<uint32_t> ParseAddress(const std::string& text);

// Empty when `text` is an address another player can have (and `*ip` is set), else a
// short reason for the player. IPv4 only: names and ports are not supported.
std::string CheckPeerAddress(const std::string& text, uint32_t* ip);

struct Interface {
  uint32_t address = 0;
  uint32_t broadcast = 0;
  uint32_t mask = 0;
};
// IPv4 interfaces that are up, excluding loopback.
std::vector<Interface> LocalInterfaces();
// The address other players should use to reach this machine: `preferred` when it is
// set and valid, else the interface of the default route when it is a LAN address,
// else the first LAN interface, else 127.0.0.1.
uint32_t PickLocalAddress(const std::string& preferred);

// --- Ports -------------------------------------------------------------------
// The game binds fixed console ports (1000 and up). Those are privileged on Linux and
// may collide with other software, so each guest port is moved into the player's
// range: guest 1000+k <-> host base+1+k for k < kGamePorts. Port 0 (any) and ports
// outside the console range pass through unchanged.
struct PortMap {
  static constexpr uint16_t kGuestFirst = 1000;
  static constexpr uint16_t kGamePorts = 16;
  uint16_t base = 36000;
  uint16_t discovery() const { return base; }
  uint16_t ToHost(uint16_t guest) const;
  uint16_t ToGuest(uint16_t host) const;
};
// Valid when base..base+kGamePorts fits below 65536 and base is not privileged.
bool IsUsableBasePort(int base);

// --- Wire format -------------------------------------------------------------

constexpr uint8_t kProtocolVersion = 1;
// Every PC runs the race itself, so all of them must drive by the same rules. Raise this
// in a release that changes how boats, tracks or races behave in Original: matches of
// another number are not joined, the player is told which version their host has.
constexpr uint16_t kLanRules = 1;
constexpr size_t kHeaderSize = 16;
constexpr size_t kMaxDatagram = 1232;  // with its headers still below the 1280 of a VPN
constexpr size_t kMaxContexts = 16;
constexpr size_t kMaxProperties = 32;
constexpr size_t kMaxQosData = 512;
constexpr size_t kMaxHostName = 15;
constexpr size_t kMaxVersion = 24;
constexpr size_t kXnAddrSize = 36;
constexpr size_t kMaxPeers = 64;
constexpr size_t kMaxSessions = 64;  // a LAN flood of announces cannot grow the table further
constexpr size_t kMaxSessionsPerSender = 4;

enum class MessageType : uint8_t { kQuery = 1, kAnnounce = 2, kLeave = 3, kJoin = 4, kAnswer = 5 };

using XnAddr = std::array<uint8_t, kXnAddrSize>;

// The random number of a running game in its XNADDR.
uint64_t IdentityOf(const XnAddr& x);

using SessionId = std::array<uint8_t, 8>;

// XSESSION_INFO, what a player needs to join: session id, host XNADDR, key.
constexpr size_t kSessionInfoSize = 8 + kXnAddrSize + 16;
using SessionInfo = std::array<uint8_t, kSessionInfoSize>;
// A new match at this host: random id and key.
SessionInfo NewSessionInfo(const XnAddr& host);

// XUSER_DATA types that are plain values: INT32 1, INT64 2, DOUBLE 3, FLOAT 5, DATETIME 7.
inline bool IsNumericPropertyType(uint8_t type) {
  return type == 1 || type == 2 || type == 3 || type == 5 || type == 7;
}

struct Property {
  uint32_t id = 0;
  uint64_t value = 0;  // raw 8 bytes of the XUSER_DATA union (numeric types only)
  uint8_t type = 0;    // XUSER_DATA_TYPE
};

struct SessionAd {
  uint64_t instance = 0;  // random per running game, identifies the sender
  SessionId session_id{};
  std::array<uint8_t, 16> key{};                  // XNKEY key exchange key
  std::array<uint8_t, kXnAddrSize> host_xnaddr{};  // guest XNADDR bytes, big-endian
  uint32_t flags = 0;
  uint32_t game_type = 0;
  uint32_t game_mode = 0;
  uint32_t max_public = 0, max_private = 0;
  uint32_t filled_public = 0, filled_private = 0;
  uint64_t host_xuid = 0;
  std::vector<std::pair<uint32_t, uint32_t>> contexts;
  std::vector<Property> properties;
  std::vector<uint8_t> qos;  // XNetQosListen data, handed to searchers by XNetQosLookup
  std::string host_name;
  std::string version;  // the port's version, only to show it
  uint16_t rules = kLanRules;
  bool locked = false;  // the host asks for a code; the code itself is never announced
};

// --- Lobby codes -----------------------------------------------------------------
// The game makes them. A code keeps players out who were not invited; it is no strong
// password, as nothing on the way is encrypted.
constexpr size_t kCodeLength = 6;
std::string NewLobbyCode();
// As typed by a player: small letters, spaces and hyphens are fine, and so are 5, 8 and 2 for S, B and Z. Empty: not a code.
std::string CleanLobbyCode(const std::string& typed);

enum class Answer : uint8_t {
  kToken = 1,   // send this token back: shows that the asking address is a real one
  kWelcome,
  kNeedsCode,
  kWrongCode,
  kTooMany,     // too many wrong codes lately, from this address or altogether
  kFull,
  kClosed,      // no match here
};

struct Message {
  MessageType type = MessageType::kQuery;
  uint64_t instance = 0;
  uint16_t rules = 0;
  SessionId session_id{};  // kLeave
  SessionAd ad;            // kAnnounce
  XnAddr xnaddr{};         // kJoin, and kAnswer when welcome
  uint64_t nonce = 0;      // kJoin; the kAnswer repeats it
  uint64_t token = 0;      // kJoin, kAnswer
  std::string code;        // kJoin, empty without one
  Answer answer = Answer::kClosed;  // kAnswer
  uint32_t seen = 0;       // kAnswer when welcome: the address the asking game has for us
};

// As large as the largest ANNOUNCE, so that a made-up sender gets nobody more than it sent.
std::vector<uint8_t> EncodeQuery(uint32_t title_id, uint64_t instance);
// Returns empty when the ad does not fit (too many contexts, properties or QoS bytes).
std::vector<uint8_t> EncodeAnnounce(uint32_t title_id, const SessionAd& ad);
std::vector<uint8_t> EncodeLeave(uint32_t title_id, uint64_t instance, const SessionId& id);
std::vector<uint8_t> EncodeJoin(uint32_t title_id, const Message& join);
std::vector<uint8_t> EncodeAnswer(uint32_t title_id, const Message& answer);
// Strict: wrong magic, version, title, type, any length or count out of range, or
// trailing bytes all reject the datagram.
std::optional<Message> Decode(const uint8_t* data, size_t size, uint32_t title_id);

// --- Who may talk to this game ---------------------------------------------------
// Every game in a match has one, not only the host: all of them talk to each other, and
// any of them can become the host. All hold the same code, so it stays valid then.
//
// An address is let in once it has shown that it receives what is sent to it (kToken)
// and, in a lobby with a code, that it knows the code. Nothing is remembered about an
// address before that. Thread-safe.
class Gate {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr size_t kMaxInside = 32;                 // a match has 8 players
  static constexpr std::chrono::seconds kIdle{60};         // may then lose the place to another
  static constexpr int kGuesses = 5, kGuessesAltogether = 20;  // wrong codes in a row, and then
  static constexpr std::chrono::seconds kNextGuess{10}, kNextAltogether{3};  // one in this time

  Gate();
  // A new match: whoever was let in before has to ask again.
  void Open(const std::string& code);
  // The match is over: nobody else gets in. Those inside stay until the next one.
  void Close();
  // Also puts everybody out.
  void Reset();
  std::string code() const;

  // `token`: the one of the request; for kToken it is set to the one to send back.
  Answer Ask(uint32_t ip, uint16_t port, uint64_t* token, const std::string& code,
             const XnAddr& xnaddr, Clock::time_point now);
  // A game this one asked, and that said welcome.
  void LetIn(uint32_t ip, const XnAddr& xnaddr, Clock::time_point now);
  bool Inside(uint32_t ip, Clock::time_point now);
  std::optional<XnAddr> Find(uint32_t ip, Clock::time_point* when = nullptr) const;
  // Where the game with this XNADDR identity is.
  std::optional<uint32_t> Locate(uint64_t identity) const;

 private:
  struct Player {
    uint32_t ip;
    XnAddr xnaddr;
    Clock::time_point when, heard;
  };
  struct Guesses {
    uint32_t ip = 0;
    double used = 0;
    Clock::time_point when;
    void Settle(Clock::time_point now, std::chrono::seconds each);
  };
  uint64_t Token(uint32_t ip, uint16_t port, uint64_t period) const;
  Guesses& Of(uint32_t ip, Clock::time_point now);

  mutable std::mutex mutex_;
  bool open_ = false;
  std::string code_;
  uint64_t key_[2];
  std::vector<Player> inside_;
  std::vector<Guesses> guesses_;  // bounded by kMaxPeers
  Guesses altogether_;
};

// --- Discovery service ---------------------------------------------------------

struct RemoteSession {
  SessionAd ad;
  uint32_t source = 0;  // sender address (host order); only it can update or end the session
  std::chrono::steady_clock::time_point last_seen;
};

struct DiscoveryStats {
  uint64_t received = 0;
  uint64_t accepted = 0;
  uint64_t rejected_source = 0;  // a match nobody asked for, from outside our networks
  uint64_t rejected_malformed = 0;
  uint64_t sent = 0;
};

class Discovery {
 public:
  struct Options {
    // Listen port, and destination port of broadcasts. 0 = any free one (tests).
    uint16_t port = 36000;
    uint32_t bind_address = 0;  // listen on this address only (0 = every interface)
    uint32_t title_id = 0;
    uint64_t instance = 0;      // 0 = pick a random one
    bool broadcast = true;      // send to every interface's broadcast address
    std::chrono::milliseconds announce_interval{1000};
    std::chrono::milliseconds expiry{4000};
  };

  Discovery() = default;
  ~Discovery();
  Discovery(const Discovery&) = delete;
  Discovery& operator=(const Discovery&) = delete;

  bool Start(const Options& options, std::string* error = nullptr);
  void Stop();
  bool running() const { return running_; }
  uint64_t instance() const { return options_.instance; }
  uint16_t port() const { return options_.port; }  // the real one once started

  // Hosting: the ad is announced now, then every announce_interval and to queries.
  void Advertise(const SessionAd& ad);
  void Unadvertise(const SessionId& id);
  bool advertising() const;

  // Searching: sends a query and waits up to `wait` (returns early once `enough`
  // sessions are known). Results are the live table, newest first.
  std::vector<RemoteSession> Search(std::chrono::milliseconds wait, size_t enough = SIZE_MAX);
  std::vector<RemoteSession> Snapshot();
  std::optional<RemoteSession> Find(const SessionId& id);
  std::optional<RemoteSession> FindByAddress(uint32_t source);
  // Matches of other LAN rules: in none of the results above, only to name them.
  std::vector<RemoteSession> OtherVersions();

  // The one address the player typed: it is asked for its match, now and every second.
  // Port 0: the discovery port.
  void Look(uint32_t address, uint16_t port = 0);
  void LookNoFurther();
  std::optional<uint32_t> looking() const;

  Gate& gate() { return gate_; }
  void SetLocalXnAddr(const XnAddr& xnaddr);
  // Asks the game at an address to let us in, until it answers or 5 s have passed. Its
  // welcome also lets it in here.
  void Ask(uint32_t address, const std::string& code, uint16_t port = 0);
  // What it said, waiting up to `wait` for it. Nullopt: nothing.
  std::optional<Answer> WaitAnswer(uint32_t address, std::chrono::milliseconds wait);
  // The address the others have for us, from the last welcome.
  std::optional<uint32_t> SeenAs(uint32_t address) const;

  DiscoveryStats stats() const;
  // Called (on the receive thread) whenever the table changes.
  void SetChangeCallback(std::function<void()> callback);

  // One received datagram. Public for the tests, which have no other addresses to send from.
  void Handle(const uint8_t* data, size_t size, uint32_t source, uint16_t source_port);

 private:
  void Run();
  void Send(const std::vector<uint8_t>& packet, std::optional<std::pair<uint32_t, uint16_t>> to);
  void Expire();
  bool ReplyAllowed(uint32_t source, std::chrono::steady_clock::time_point now);

  Options options_;
  std::atomic<bool> running_{false};
  intptr_t socket_ = -1;
  std::thread thread_;
  mutable std::mutex mutex_;
  std::condition_variable changed_;
  std::optional<SessionAd> advertised_;
  std::vector<RemoteSession> sessions_;
  struct Question {
    uint32_t ip;
    uint16_t port;
    std::string code;
    uint64_t nonce, token = 0;
    int tokens = 0;
    std::chrono::steady_clock::time_point next, until;
    std::optional<Answer> answer;
    bool done = false;
    uint32_t seen = 0;
  };
  Question* Asked(uint32_t ip);
  void SendJoin(Question& q);
  bool Ours(uint32_t ip) const;  // private, or in the network of one of our interfaces

  Gate gate_;
  std::vector<Question> questions_;  // bounded by kMaxPeers, oldest first
  std::vector<Interface> interfaces_;
  std::optional<std::pair<uint32_t, uint16_t>> look_;
  std::chrono::steady_clock::time_point next_look_{};
  std::optional<XnAddr> local_xnaddr_;
  std::vector<std::pair<uint32_t, std::chrono::steady_clock::time_point>> replies_;  // bounded
  DiscoveryStats stats_;
  std::function<void()> on_change_;
  std::chrono::steady_clock::time_point next_announce_{};
};

// > 0 when the socket has data within timeout_ms (poll on POSIX, select on Windows).
int WaitReadable(intptr_t socket, int timeout_ms);
// recvfrom that never waits, whatever the socket's own mode is (and without changing
// it): WaitReadable alone is no promise, as another thread can take the datagram first.
// Returns the size and the sender (host order), or -1 with the native error set
// (EAGAIN / WSAEWOULDBLOCK when nothing is there). On Windows this needs every reader
// of the socket to come through here.
int ReceiveNow(intptr_t socket, void* buffer, size_t size, uint32_t* ip, uint16_t* port);
#if !defined(_WIN32)
// The console's ioctlsocket(FIONBIO). Its number, 0x8004667E, is the one Windows has;
// Linux has another and refuses it. Returns false with errno set.
constexpr uint32_t kConsoleFionbio = 0x8004667E;
bool SetNonBlocking(intptr_t socket, bool on);
#endif

// From the system's own source: codes, tokens and keys must not be guessed.
uint64_t RandomU64();
void RandomBytes(uint8_t* out, size_t size);

}  // namespace ht::lan
