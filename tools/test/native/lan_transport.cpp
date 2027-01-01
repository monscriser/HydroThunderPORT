// Tests for the LAN play transport (app/src/ht_lan_transport.*). No game files needed.
// Linux:   clang++ -std=c++20 lan_transport.cpp ../../../app/src/ht_lan_transport.cpp -pthread -o lan_transport
// Windows: clang++ -std=c++20 lan_transport.cpp ../../../app/src/ht_lan_transport.cpp -static -lws2_32 -liphlpapi -o lan_transport.exe
//
//   lan_transport              unit + loopback tests on this machine
//   lan_transport host [base]  play the host on a real network (two machines)
//   lan_transport join [base]  find that host, exchange data both ways, see it leave
//
// host/join use broadcast discovery like the game does. Add an address after the port
// (e.g. "join 36000 192.168.1.20") to ask that machine directly, like the game's Join by
// address. The host's lobby has the code K7MPXQ.
#include "../../../app/src/ht_lan_transport.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using Sock = SOCKET;
static void CloseSock(Sock s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using Sock = int;
static void CloseSock(Sock s) { close(s); }
#endif

using namespace ht::lan;
using namespace std::chrono_literals;

namespace {

int g_failures = 0;
int g_checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++g_checks;                                                         \
    if (!(cond)) {                                                      \
      ++g_failures;                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

constexpr uint32_t kTitle = 0x5841096A;
constexpr uint32_t kLoopback = 0x7F000001;

SessionAd SampleAd() {
  SessionAd ad;
  ad.instance = 0x1122334455667788ull;
  for (uint8_t i = 0; i < 8; ++i) ad.session_id[i] = uint8_t(0xA0 + i);
  for (uint8_t i = 0; i < 16; ++i) ad.key[i] = uint8_t(i * 7);
  for (uint8_t i = 0; i < kXnAddrSize; ++i) ad.host_xnaddr[i] = uint8_t(i);
  ad.flags = 0x2B;
  ad.game_type = 1;
  ad.game_mode = 2;
  ad.max_public = 8;
  ad.filled_public = 1;
  ad.host_xuid = 0x0009000012345678ull;
  ad.contexts = {{0x8001, 3}, {0x800B, 1}};
  ad.properties = {{0x10000001, 42, 1}, {0x30000002, 0x4045000000000000ull, 3}};
  ad.qos = {1, 2, 3, 4, 5};
  ad.host_name = "Player 1";
  ad.version = "2.0.0";
  return ad;
}

bool SameAd(const SessionAd& a, const SessionAd& b) {
  if (a.contexts.size() != b.contexts.size() || a.properties.size() != b.properties.size())
    return false;
  for (size_t i = 0; i < a.properties.size(); ++i)
    if (a.properties[i].id != b.properties[i].id || a.properties[i].value != b.properties[i].value ||
        a.properties[i].type != b.properties[i].type)
      return false;
  return a.instance == b.instance && a.session_id == b.session_id && a.key == b.key &&
         a.host_xnaddr == b.host_xnaddr && a.flags == b.flags && a.game_type == b.game_type &&
         a.game_mode == b.game_mode && a.max_public == b.max_public &&
         a.max_private == b.max_private && a.filled_public == b.filled_public &&
         a.filled_private == b.filled_private && a.host_xuid == b.host_xuid &&
         a.contexts == b.contexts && a.qos == b.qos && a.host_name == b.host_name &&
         a.version == b.version && a.rules == b.rules && a.locked == b.locked;
}

// --- unit ------------------------------------------------------------------------

void TestAddresses() {
  CHECK(IsPrivateAddress(*ParseAddress("10.1.2.3")));
  CHECK(IsPrivateAddress(*ParseAddress("172.16.0.1")));
  CHECK(IsPrivateAddress(*ParseAddress("172.31.255.255")));
  CHECK(!IsPrivateAddress(*ParseAddress("172.32.0.1")));
  CHECK(!IsPrivateAddress(*ParseAddress("172.15.0.1")));
  CHECK(IsPrivateAddress(*ParseAddress("192.168.201.128")));
  CHECK(!IsPrivateAddress(*ParseAddress("192.169.0.1")));
  CHECK(IsPrivateAddress(*ParseAddress("169.254.10.10")));
  CHECK(IsPrivateAddress(*ParseAddress("127.0.0.1")));
  CHECK(!IsPrivateAddress(*ParseAddress("8.8.8.8")));
  CHECK(!IsPrivateAddress(*ParseAddress("100.64.0.1")));
  CHECK(!IsPrivateAddress(*ParseAddress("255.255.255.255")));
  CHECK(!ParseAddress(""));
  CHECK(!ParseAddress("1.2.3"));
  CHECK(!ParseAddress("1.2.3.4.5"));
  CHECK(!ParseAddress("256.1.1.1"));
  CHECK(!ParseAddress("1.2.3.4 "));
  CHECK(!ParseAddress("a.b.c.d"));
  CHECK(!ParseAddress("1..2.3"));
  CHECK(ParseAddress("0.0.0.0") == 0u);
  CHECK(AddressToString(*ParseAddress("192.168.1.20")) == "192.168.1.20");
}

void TestTypedAddress() {
  uint32_t ip = 0;
  CHECK(CheckPeerAddress("192.168.1.20", &ip).empty() && ip == *ParseAddress("192.168.1.20"));
  CHECK(CheckPeerAddress("100.101.102.103", &ip).empty());  // a VPN friend
  CHECK(CheckPeerAddress("26.1.2.3", nullptr).empty());
  ip = 7;
  CHECK(!CheckPeerAddress("", &ip).empty() && ip == 7);
  CHECK(!CheckPeerAddress("192.168.1.20:36000", &ip).empty() && ip == 7);
  CHECK(!CheckPeerAddress("fe80::1", &ip).empty());
  CHECK(!CheckPeerAddress("friend.local", &ip).empty());
  CHECK(!CheckPeerAddress("1.2.3", &ip).empty());
  CHECK(!CheckPeerAddress("1.2.3.4.5", &ip).empty());
  CHECK(!CheckPeerAddress("300.1.1.1", &ip).empty());
  CHECK(!CheckPeerAddress("1.2.3.4 x", &ip).empty());
  CHECK(!CheckPeerAddress("0.0.0.0", &ip).empty());
  CHECK(!CheckPeerAddress("0.1.2.3", &ip).empty());
  CHECK(!CheckPeerAddress("224.0.0.1", &ip).empty());
  CHECK(!CheckPeerAddress("255.255.255.255", &ip).empty() && ip == 7);
}

void TestCodes() {
  std::string all;
  for (int i = 0; i < 500; ++i) {
    const auto code = NewLobbyCode();
    CHECK(code.size() == kCodeLength && CleanLobbyCode(code) == code);
    all += code;
  }
  // Nothing that is easily read as something else; every other letter does turn up.
  CHECK(all.find_first_of("01258ILO") == std::string::npos);
  CHECK(std::all_of(std::begin("34679ABCDEFGHJKMNPQRSTUVWXYZ"), std::end("34679ABCDEFGHJKMNPQRSTUVWXYZ") - 1,
                    [&](char c) { return all.find(c) != std::string::npos; }));
  CHECK(NewLobbyCode() != NewLobbyCode());
  CHECK(CleanLobbyCode("k7mpxq") == "K7MPXQ" && CleanLobbyCode(" K7M-pxq ") == "K7MPXQ");
  CHECK(CleanLobbyCode("58258z") == "SBZSBZ");
  for (const char* no : {"", "K7MPX", "K7MPXQQ", "K7MPX0", "K7MPX1", "K7MP.Q", "      "})
    CHECK(CleanLobbyCode(no).empty());
}

void TestPorts() {
  PortMap map;
  map.base = 36000;
  CHECK(map.discovery() == 36000);
  CHECK(map.ToHost(1000) == 36001);
  CHECK(map.ToHost(1015) == 36016);
  CHECK(map.ToHost(1016) == 1016);
  CHECK(map.ToHost(0) == 0);
  CHECK(map.ToHost(3074) == 3074);
  CHECK(map.ToGuest(36001) == 1000);
  CHECK(map.ToGuest(36016) == 1015);
  CHECK(map.ToGuest(36000) == 36000);
  CHECK(map.ToGuest(36017) == 36017);
  for (uint16_t p = 1000; p < 1016; ++p) CHECK(map.ToGuest(map.ToHost(p)) == p);
  CHECK(IsUsableBasePort(36000));
  CHECK(!IsUsableBasePort(1000));
  CHECK(!IsUsableBasePort(65530));
  CHECK(!IsUsableBasePort(-1));
}

void TestRoundTrip() {
  const SessionAd ad = SampleAd();
  const auto packet = EncodeAnnounce(kTitle, ad);
  CHECK(!packet.empty() && packet.size() <= kMaxDatagram);
  auto m = Decode(packet.data(), packet.size(), kTitle);
  CHECK(m && m->type == MessageType::kAnnounce && SameAd(m->ad, ad));

  const auto query = EncodeQuery(kTitle, 77);
  m = Decode(query.data(), query.size(), kTitle);
  CHECK(m && m->type == MessageType::kQuery && m->instance == 77);

  const auto leave = EncodeLeave(kTitle, 78, ad.session_id);
  m = Decode(leave.data(), leave.size(), kTitle);
  CHECK(m && m->type == MessageType::kLeave && m->instance == 78 &&
        m->session_id == ad.session_id);

  for (const char* code : {"", "K7MPXQ"}) {
    Message join;
    join.instance = 79, join.nonce = 80, join.token = 81, join.xnaddr = ad.host_xnaddr, join.code = code;
    const auto packet = EncodeJoin(kTitle, join);
    m = Decode(packet.data(), packet.size(), kTitle);
    CHECK(m && m->type == MessageType::kJoin && m->instance == 79 && m->nonce == 80 && m->token == 81 &&
          m->xnaddr == ad.host_xnaddr && m->code == code);
    for (size_t n = 0; n < packet.size(); ++n) CHECK(!Decode(packet.data(), n, kTitle));
    auto odd = packet;
    odd[odd.size() - 1] = 'O';  // no letter of a code
    CHECK(!Decode(odd.data(), odd.size(), kTitle));

    Message answer = join;
    answer.answer = Answer::kWelcome, answer.seen = kLoopback;
    const auto reply = EncodeAnswer(kTitle, answer);
    m = Decode(reply.data(), reply.size(), kTitle);
    CHECK(m && m->type == MessageType::kAnswer && m->nonce == 80 && m->token == 81 &&
          m->answer == Answer::kWelcome && m->seen == kLoopback && m->xnaddr == ad.host_xnaddr);
    for (size_t n = 0; n < reply.size(); ++n) CHECK(!Decode(reply.data(), n, kTitle));
    odd = reply;
    odd[odd.size() - 1] = 99;
    CHECK(!Decode(odd.data(), odd.size(), kTitle));
    // Whoever asks gets no more back than was sent.
    CHECK(reply.size() <= packet.size());
  }
  Message wrong;
  wrong.instance = 1, wrong.code = "abc";
  CHECK(EncodeJoin(kTitle, wrong).empty());
  CHECK(query.size() == kMaxDatagram);  // as large as any ANNOUNCE
  auto filled = query;
  filled.back() = 1;
  CHECK(!Decode(filled.data(), filled.size(), kTitle));

  // The announcement says that there is a code, and nothing about it.
  SessionAd locked = ad;
  locked.locked = true;
  const auto locked_packet = EncodeAnnounce(kTitle, locked);
  m = Decode(locked_packet.data(), locked_packet.size(), kTitle);
  CHECK(m && m->ad.locked && SameAd(m->ad, locked));
  size_t differ = 0;
  for (size_t i = 0; i < packet.size(); ++i) differ += packet[i] != locked_packet[i];
  CHECK(locked_packet.size() == packet.size() && differ == 1);

  // Largest allowed ad still fits one datagram.
  SessionAd big = ad;
  big.contexts.assign(kMaxContexts, {1, 2});
  big.properties.assign(kMaxProperties, {0x10000003, 4, 1});
  big.qos.assign(kMaxQosData, 0x5A);
  big.host_name = std::string(kMaxHostName, 'x');
  big.version = std::string(kMaxVersion, '9');
  const auto big_packet = EncodeAnnounce(kTitle, big);
  CHECK(!big_packet.empty());
  m = Decode(big_packet.data(), big_packet.size(), kTitle);
  CHECK(m && SameAd(m->ad, big));

  // Anything over the limits is refused at encode time.
  SessionAd over = ad;
  over.qos.assign(kMaxQosData + 1, 0);
  CHECK(EncodeAnnounce(kTitle, over).empty());
  over = ad;
  over.contexts.assign(kMaxContexts + 1, {1, 2});
  CHECK(EncodeAnnounce(kTitle, over).empty());
  over = ad;
  over.host_name = "bad\nname";
  CHECK(EncodeAnnounce(kTitle, over).empty());
  over = ad;
  over.version = std::string(kMaxVersion + 1, '9');
  CHECK(EncodeAnnounce(kTitle, over).empty());
}

void TestMalformed() {
  const auto good = EncodeAnnounce(kTitle, SampleAd());
  // Wrong title / magic / version / flags.
  CHECK(!Decode(good.data(), good.size(), kTitle + 1));
  CHECK(!Decode(nullptr, 0, kTitle));
  auto bad = good;
  bad[0] = 'X';
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[4] = kProtocolVersion + 1;
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[5] = 9;  // unknown type
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[6] = 1;  // flags must be zero
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  // Every truncation and one trailing byte.
  for (size_t n = 0; n < good.size(); ++n) CHECK(!Decode(good.data(), n, kTitle));
  bad = good;
  bad.push_back(0);
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  // Payload length that disagrees with the datagram.
  bad = good;
  bad[13] ^= 1;
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  // Counts beyond the limits, slot counts that make no sense.
  const size_t counts = kHeaderSize + 8 + 8 + 16 + kXnAddrSize + 4 * 7 + 8;
  bad = good;
  bad[counts] = uint8_t(kMaxContexts + 1);
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[counts + 1] = 0xFF;
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[counts + 2] = 0xFF;  // qos length high byte
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[counts + 5] = uint8_t(kMaxVersion + 1);
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  const size_t filled_public = kHeaderSize + 8 + 8 + 16 + kXnAddrSize + 4 * 5;
  bad[filled_public + 3] = 9;  // filled 9 > max 8
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  bad = good;
  bad[bad.size() - 1] = 0x01;  // control character in the host name
  CHECK(!Decode(bad.data(), bad.size(), kTitle));
  // A query whose instance is zero is not a real sender.
  const auto zero = EncodeQuery(kTitle, 0);
  CHECK(!Decode(zero.data(), zero.size(), kTitle));
  // Well-formed but hostile properties: text/binary values (a length and pointer the
  // sender would choose) and a type that disagrees with the property id.
  for (const Property& p : {Property{0x40000001, 0x0000100040000000ull, 4},
                            Property{0x60000001, 0x0000100040000000ull, 6},
                            Property{0x10000001, 0, 2}, Property{0x00000001, 0, 0}}) {
    SessionAd hostile = SampleAd();
    hostile.properties = {p};
    const auto packet = EncodeAnnounce(kTitle, hostile);
    CHECK(!packet.empty() && !Decode(packet.data(), packet.size(), kTitle));
  }
  // Oversized datagram.
  std::vector<uint8_t> huge(kMaxDatagram + 1, 0);
  std::memcpy(huge.data(), good.data(), kHeaderSize);
  CHECK(!Decode(huge.data(), huge.size(), kTitle));

  // Random garbage and random bit flips must never crash, and garbage must not decode.
  std::mt19937 rng(1234);
  int decoded_garbage = 0;
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> noise(rng() % (kMaxDatagram + 8));
    for (auto& b : noise) b = uint8_t(rng());
    if (Decode(noise.data(), noise.size(), kTitle)) ++decoded_garbage;
  }
  CHECK(decoded_garbage == 0);
  for (int i = 0; i < 20000; ++i) {
    auto flipped = good;
    flipped[rng() % flipped.size()] ^= uint8_t(1u << (rng() % 8));
    (void)Decode(flipped.data(), flipped.size(), kTitle);  // must simply not crash
  }
}

// --- loopback --------------------------------------------------------------------
// Every socket here binds port 0 and reads the port back, so runs can share a machine,
// and nothing waits a fixed time for something to happen.

// Polls until `done` holds; false when it does not within `limit`.
template <typename Done>
bool WaitFor(Done done, std::chrono::milliseconds limit = 10s) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (!done()) {
    if (std::chrono::steady_clock::now() >= end) return false;
    std::this_thread::sleep_for(2ms);
  }
  return true;
}

// Entries last a minute, so a busy machine cannot expire one that a test looks for.
Discovery::Options LoopbackOptions() {
  Discovery::Options o;
  o.port = 0;
  o.title_id = kTitle;
  o.broadcast = false;
  o.announce_interval = 200ms;
  o.expiry = 60s;
  return o;
}

Sock UdpSocket(uint16_t port, uint32_t address = INADDR_ANY) {
  Sock s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(address);
  bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a));
#if defined(_WIN32)
  DWORD ms = 2000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
  timeval tv{2, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
  return s;
}

uint16_t PortOf(Sock s) {
  sockaddr_in a{};
  socklen_t len = sizeof(a);
  getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
  return ntohs(a.sin_port);
}

void SendUdp(Sock s, uint32_t ip, uint16_t port, const void* data, size_t size) {
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(port);
  to.sin_addr.s_addr = htonl(ip);
  sendto(s, static_cast<const char*>(data), int(size), 0, reinterpret_cast<sockaddr*>(&to),
         sizeof(to));
}

// Receives one datagram; returns its size (or -1) and the sender.
int RecvUdp(Sock s, std::vector<uint8_t>& buf, uint32_t* ip, uint16_t* port) {
  sockaddr_in from{};
  socklen_t len = sizeof(from);
  buf.resize(2048);
  const int got = recvfrom(s, reinterpret_cast<char*>(buf.data()), int(buf.size()), 0,
                           reinterpret_cast<sockaddr*>(&from), &len);
  if (got >= 0) {
    if (ip) *ip = ntohl(from.sin_addr.s_addr);
    if (port) *port = ntohs(from.sin_port);
  }
  return got;
}

// A game socket as the runtime makes it: blocking, no timeout.
Sock GameSocket() {
  Sock s = UdpSocket(0);
#if defined(_WIN32)
  DWORD none = 0;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&none), sizeof(none));
#else
  timeval none{};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &none, sizeof(none));
#endif
  return s;
}

bool WouldBlock() {
#if defined(_WIN32)
  return WSAGetLastError() == WSAEWOULDBLOCK;
#else
  return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

// ReceiveNow on an empty socket: what a reader does whose datagram was just taken.
void TestReceiveNow() {
  Sock s = GameSocket(), sender = UdpSocket(0);
  char buf[64];
  uint32_t ip = 0;
  uint16_t port = 0;
  auto returns_at_once = [&] {
    std::atomic<bool> done{false}, empty{false};
    std::thread reader([&] {
      empty = ReceiveNow(intptr_t(s), buf, sizeof(buf), &ip, &port) == -1 && WouldBlock();
      done = true;
    });
    const bool in_time = WaitFor([&] { return done.load(); }, 5s);
    if (!in_time) SendUdp(sender, kLoopback, PortOf(s), "x", 1);  // let it go
    reader.join();
    return in_time && empty;
  };
  auto receives = [&] {
    SendUdp(sender, kLoopback, PortOf(s), "data", 4);
    return WaitReadable(intptr_t(s), 5000) > 0 &&
           ReceiveNow(intptr_t(s), buf, sizeof(buf), &ip, &port) == 4 &&
           std::memcmp(buf, "data", 4) == 0 && ip == kLoopback && port == PortOf(sender);
  };
  CHECK(returns_at_once());
  CHECK(receives());
  CHECK(returns_at_once());
  // The socket itself is still blocking.
#if defined(_WIN32)
  DWORD ms = 50;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
  CHECK(recv(s, buf, sizeof(buf), 0) < 0 && WSAGetLastError() == WSAETIMEDOUT);
  u_long on = 1;
  ioctlsocket(s, FIONBIO, &on);
#else
  CHECK((fcntl(s, F_GETFL) & O_NONBLOCK) == 0);
  // What the game's ioctlsocket(FIONBIO) becomes on Linux: on, off and on again.
  CHECK(SetNonBlocking(intptr_t(s), true) && (fcntl(s, F_GETFL) & O_NONBLOCK) != 0);
  CHECK(recv(s, buf, sizeof(buf), 0) < 0 && WouldBlock());
  CHECK(SetNonBlocking(intptr_t(s), false) && (fcntl(s, F_GETFL) & O_NONBLOCK) == 0);
  CHECK(SetNonBlocking(intptr_t(s), true));
  CHECK(!SetNonBlocking(-1, true) && errno == EBADF);
#endif
  // The same when the game made it non-blocking.
  CHECK(returns_at_once());
  CHECK(receives());
  CloseSock(s);
  CloseSock(sender);
}

// Two readers on one socket, as the game thread and the receive worker are. The worker
// holds a lock that closing the socket needs too, so it must never wait for a datagram
// that the other reader took.
void TestTwoReaders() {
  Sock s = GameSocket(), sender = UdpSocket(0);
  const uint16_t port = PortOf(s);
  std::timed_mutex pending;  // PendingReceives' lock
  std::atomic<bool> stop{false}, closing{false};
  std::atomic<int> received{0}, finished{0};
  auto read = [&] {
    char buf[64];
    if (WaitReadable(intptr_t(s), 0) > 0 &&
        ReceiveNow(intptr_t(s), buf, sizeof(buf), nullptr, nullptr) > 0)
      ++received;
  };
  std::thread game([&] {
    while (!stop) read();
    ++finished;
  });
  std::thread worker([&] {
    while (!stop) {
      if (closing) {
        std::this_thread::yield();
        continue;
      }
      std::lock_guard<std::timed_mutex> lock(pending);
      read();
    }
    ++finished;
  });
  int stuck_at = -1;
  const auto end = std::chrono::steady_clock::now() + 2s;  // enough on a busy machine
  for (int i = 0; i < 3000 && stuck_at < 0 && std::chrono::steady_clock::now() < end; ++i) {
    SendUdp(sender, kLoopback, port, "x", 1);
    const auto limit = std::chrono::steady_clock::now() + 5s;
    while (received <= i && std::chrono::steady_clock::now() < limit) std::this_thread::yield();
    closing = true;  // take the lock as Cancel() does for closesocket
    if (received <= i || !pending.try_lock_for(5s)) {
      stuck_at = i;
    } else {
      pending.unlock();
    }
    closing = false;
  }
  if (stuck_at >= 0) std::printf("two readers: stuck after datagram %d\n", stuck_at);
  CHECK(stuck_at < 0);
  stop = true;
  CHECK(WaitFor([&] { return finished == 2; }, 5s));
  while (finished < 2) {  // let a stuck reader go, so the test ends
    SendUdp(sender, kLoopback, port, "x", 1);
    std::this_thread::sleep_for(2ms);
  }
  game.join();
  worker.join();
  CloseSock(s);
  CloseSock(sender);
}

// Returns once `d` has handled everything sent from `s` before this call: datagrams
// arrive in order, and only this one-byte one is malformed.
bool Handled(Discovery& d, Sock s) {
  const auto before = d.stats().rejected_malformed;
  SendUdp(s, kLoopback, d.port(), "x", 1);
  return WaitFor([&] { return d.stats().rejected_malformed > before; });
}

void TestLoopback() {
  Discovery host, joiner;
  std::string error;
  CHECK(host.Start(LoopbackOptions(), &error));
  CHECK(joiner.Start(LoopbackOptions(), &error));
  if (!host.running() || !joiner.running()) {
    std::printf("loopback: cannot start (%s)\n", error.c_str());
    return;
  }
  CHECK(host.port() != 0 && joiner.port() != 0 && host.port() != joiner.port());
  joiner.Look(kLoopback, host.port());
  host.Look(kLoopback, joiner.port());  // announces go there, too
  // Nothing hosted yet.
  CHECK(joiner.Search(300ms).empty());

  // Discovery and join.
  SessionAd ad = SampleAd();
  host.Advertise(ad);
  auto found = joiner.Search(10s, 1);
  CHECK(found.size() == 1);
  if (found.size() == 1) {
    CHECK(found[0].ad.session_id == ad.session_id && found[0].source == kLoopback);
    CHECK(found[0].ad.instance == host.instance());
    CHECK(found[0].ad.qos == ad.qos);
  }
  CHECK(joiner.Find(ad.session_id).has_value());
  CHECK(joiner.FindByAddress(kLoopback).has_value());
  // The host does not list its own session.
  CHECK(host.Snapshot().empty());

  // Updates replace the entry (slots filled after a join).
  ad.filled_public = 2;
  host.Advertise(ad);
  CHECK(WaitFor([&] {
    auto updated = joiner.Find(ad.session_id);
    return updated && updated->ad.filled_public == 2;
  }));

  // Game data both ways through the port map, as the game sockets do: the map is based
  // on the free port each side got, so that port is console port 1000.
  Sock host_game = UdpSocket(0);
  Sock join_game = UdpSocket(0);
  PortMap host_map{uint16_t(PortOf(host_game) - 1)}, join_map{uint16_t(PortOf(join_game) - 1)};
  const char hello[] = "joiner->host";
  SendUdp(join_game, kLoopback, host_map.ToHost(1000), hello, sizeof(hello));
  std::vector<uint8_t> buf;
  uint32_t from_ip = 0;
  uint16_t from_port = 0;
  CHECK(RecvUdp(host_game, buf, &from_ip, &from_port) == int(sizeof(hello)) &&
        std::memcmp(buf.data(), hello, sizeof(hello)) == 0);
  CHECK(IsPrivateAddress(from_ip) && join_map.ToGuest(from_port) == 1000);
  const char reply[] = "host->joiner";
  SendUdp(host_game, from_ip, from_port, reply, sizeof(reply));
  CHECK(RecvUdp(join_game, buf, nullptr, nullptr) == int(sizeof(reply)) &&
        std::memcmp(buf.data(), reply, sizeof(reply)) == 0);
  CloseSock(host_game);
  CloseSock(join_game);

  // Malformed datagrams at the discovery port: counted, ignored, service keeps going.
  const auto before = joiner.stats().rejected_malformed;
  Sock attacker = UdpSocket(0);
  std::mt19937 rng(99);
  for (unsigned i = 0; i < 300; ++i) {
    std::vector<uint8_t> noise(rng() % 1400);
    for (auto& b : noise) b = uint8_t(rng());
    if (noise.size() >= 4 && i % 2) std::memcpy(noise.data(), "HTLN", 4);
    SendUdp(attacker, kLoopback, joiner.port(), noise.data(), noise.size());
    // Paced so the socket buffer does not drop the burst before it is counted.
    if (i % 20 == 19)
      CHECK(WaitFor([&] { return joiner.stats().rejected_malformed >= before + i + 1; }));
  }
  std::vector<uint8_t> oversized(4000, 0x41);
  SendUdp(attacker, kLoopback, joiner.port(), oversized.data(), oversized.size());
  CloseSock(attacker);
  CHECK(WaitFor([&] { return joiner.stats().rejected_malformed >= before + 301; }));
  CHECK(joiner.running());
  CHECK(joiner.Search(10s, 1).size() == 1);  // still works

  // Host leaves the lobby: LEAVE removes it at once (it would not expire for a minute).
  host.Unadvertise(ad.session_id);
  CHECK(WaitFor([&] { return !joiner.Find(ad.session_id); }));

  // A flood of announces with new session ids cannot grow the table without bound,
  // and the sessions already listed stay listed.
  host.Advertise(ad);
  CHECK(joiner.Search(10s, 1).size() == 1);
  Sock flood = UdpSocket(0, kLoopback);
  for (int i = 0; i < 100; ++i) {
    SessionAd fake = SampleAd();
    fake.instance = 0xF000 + i;
    fake.session_id[7] = uint8_t(i);
    fake.session_id[6] = 0xEE;
    const auto p = EncodeAnnounce(kTitle, fake);
    SendUdp(flood, kLoopback, joiner.port(), p.data(), p.size());
    if (i % 20 == 19) CHECK(Handled(joiner, flood));
  }
  CHECK(joiner.Snapshot().size() == kMaxSessionsPerSender);  // the real host shares 127.0.0.1
  CHECK(joiner.Find(ad.session_id).has_value());

  // An announce that reuses the id of a listed session cannot take it over.
  SessionAd hijack = SampleAd();
  hijack.instance = 0xBAD;
  hijack.host_name = "hijack";
  const auto steal = EncodeAnnounce(kTitle, hijack);
  SendUdp(flood, kLoopback, joiner.port(), steal.data(), steal.size());
  CHECK(Handled(joiner, flood));
  auto kept = joiner.Find(ad.session_id);
  CHECK(kept && kept->ad.host_name == ad.host_name && kept->ad.instance == host.instance());
  CloseSock(flood);

  // A hostile announce claiming a public host address: players only ever see the
  // address the packet came from.
  Sock evil = UdpSocket(0, kLoopback + 1);
  SessionAd liar = SampleAd();
  liar.instance = 0xBAD;
  liar.session_id[0] = 0x42;
  for (size_t at : {size_t(0), size_t(4), size_t(16)}) {
    liar.host_xnaddr[at] = 8, liar.host_xnaddr[at + 1] = 8;
    liar.host_xnaddr[at + 2] = 8, liar.host_xnaddr[at + 3] = 8;
  }
  const auto lie = EncodeAnnounce(kTitle, liar);
  SendUdp(evil, kLoopback, joiner.port(), lie.data(), lie.size());
  CHECK(Handled(joiner, evil));
  auto pinned = joiner.Find(liar.session_id);
  CHECK(pinned && pinned->ad.host_xnaddr[0] == 127 && pinned->ad.host_xnaddr[4] == 127 &&
        pinned->ad.host_xnaddr[16] == 127 && pinned->ad.host_xnaddr[3] == 2);

  // A burst of queries from one sender gets few answers (one per 250 ms), so a small
  // spoofed query cannot be turned into a stream of large announces.
  const auto query = EncodeQuery(kTitle, 0x5151);
  const auto burst_start = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) SendUdp(evil, kLoopback, host.port(), query.data(), query.size());
  CHECK(Handled(host, evil));
  const auto burst = std::chrono::steady_clock::now() - burst_start;
  int answers = 0;
  std::vector<uint8_t> answer;
  while (WaitReadable(intptr_t(evil), answers ? 200 : 10000) > 0 &&
         RecvUdp(evil, answer, nullptr, nullptr) > 0)
    ++answers;
  CHECK(answers >= 1 && answers <= 1 + burst / 250ms);
  CloseSock(evil);

  // The typed address is asked again and again, until the player looks elsewhere.
  Discovery looker;
  CHECK(looker.Start(LoopbackOptions(), &error));
  looker.Search(50ms);
  CHECK(looker.stats().sent == 0 && !looker.looking());
  looker.Look(kLoopback + 5, 47301);
  CHECK(looker.looking() == kLoopback + 5);
  CHECK(WaitFor([&] { return looker.stats().sent >= 3; }));
  looker.LookNoFurther();
  const auto sent_before = looker.stats().sent;
  looker.Search(500ms);
  CHECK(looker.stats().sent == sent_before && !looker.looking());
  looker.Stop();

  // Host vanishes without a word (crash, cable pulled): announces, then silence. Its
  // entry expires, while a host that keeps announcing stays.
  Discovery::Options brief = LoopbackOptions();
  brief.expiry = 2s;
  Discovery watcher;
  CHECK(watcher.Start(brief, &error));
  watcher.Look(kLoopback, host.port());
  Sock ghost = UdpSocket(0);
  SessionAd ghost_ad = SampleAd();
  ghost_ad.instance = 0xDEADBEEF;
  ghost_ad.session_id[0] ^= 0xFF;
  const auto packet = EncodeAnnounce(kTitle, ghost_ad);
  const auto ghost_start = std::chrono::steady_clock::now();
  CHECK(WaitFor([&] {
    SendUdp(ghost, kLoopback, watcher.port(), packet.data(), packet.size());
    return watcher.Find(ghost_ad.session_id).has_value();
  }));
  CloseSock(ghost);
  CHECK(WaitFor([&] { return !watcher.Find(ghost_ad.session_id); }));
  CHECK(std::chrono::steady_clock::now() - ghost_start >= brief.expiry);
  CHECK(WaitFor([&] { return watcher.Find(ad.session_id).has_value(); }));
  watcher.Stop();

  // Host stops cleanly (quits the game): Stop() sends LEAVE.
  CHECK(joiner.Find(ad.session_id).has_value());
  host.Stop();
  CHECK(WaitFor([&] { return !joiner.Find(ad.session_id); }));
  joiner.Stop();
}

// The ids of a session travel in every announce, so anyone on the network knows them:
// only the address the session was found at can change or end it.
void TestOnlyTheHostChangesASession() {
  Discovery::Options options = LoopbackOptions();
  Discovery joiner;
  std::string error;
  CHECK(joiner.Start(options, &error));
  Sock host = UdpSocket(0, kLoopback), other = UdpSocket(0, kLoopback + 1);
  auto send = [&](Discovery& to, Sock from, const std::vector<uint8_t>& packet) {
    SendUdp(from, kLoopback, to.port(), packet.data(), packet.size());
    CHECK(Handled(to, from));
  };
  SessionAd ad = SampleAd();
  const auto announce = EncodeAnnounce(kTitle, ad);
  const auto leave = EncodeLeave(kTitle, ad.instance, ad.session_id);
  send(joiner, host, announce);
  auto listed = joiner.Find(ad.session_id);
  CHECK(listed && listed->source == kLoopback);

  // Another PC repeats the ids: no move, no change, no removal.
  SessionAd moved = ad;
  moved.host_name = "moved";
  send(joiner, other, EncodeAnnounce(kTitle, moved));
  listed = joiner.Find(ad.session_id);
  CHECK(listed && listed->source == kLoopback && listed->ad.host_xnaddr[3] == 1 &&
        listed->ad.host_name == ad.host_name);
  send(joiner, other, leave);
  CHECK(joiner.Find(ad.session_id).has_value());

  // The host itself still can.
  ad.filled_public = 5;
  send(joiner, host, EncodeAnnounce(kTitle, ad));
  listed = joiner.Find(ad.session_id);
  CHECK(listed && listed->ad.filled_public == 5);
  send(joiner, host, leave);
  CHECK(!joiner.Find(ad.session_id));
  joiner.Stop();

  // A host heard from two addresses (LAN and VPN) is listed once, at the first. When
  // that one goes silent, or the host's address changed, the other takes over as soon
  // as the old entry expires.
  options.expiry = 2s;
  Discovery watcher;
  CHECK(watcher.Start(options, &error));
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 3; ++i) {
    send(watcher, host, announce);
    send(watcher, other, announce);
  }
  auto sessions = watcher.Snapshot();
  CHECK(sessions.size() == 1 && sessions[0].source == kLoopback);
  CHECK(WaitFor([&] {
    SendUdp(other, kLoopback, watcher.port(), announce.data(), announce.size());
    listed = watcher.Find(ad.session_id);
    return listed && listed->source == kLoopback + 1;
  }));
  CHECK(std::chrono::steady_clock::now() - start >= options.expiry);
  CHECK(listed && listed->ad.host_xnaddr[3] == 2);  // players connect to the new address
  watcher.Stop();
  CloseSock(host);
  CloseSock(other);
}

// A host whose version races by other rules is never a match to join, only one to name.
void TestOtherRules() {
  Discovery joiner;
  std::string error;
  CHECK(joiner.Start(LoopbackOptions(), &error));
  Sock host = UdpSocket(0, kLoopback);
  auto send = [&](const std::vector<uint8_t>& packet) {
    SendUdp(host, kLoopback, joiner.port(), packet.data(), packet.size());
    CHECK(Handled(joiner, host));
  };
  SessionAd ad = SampleAd();
  ad.rules = kLanRules + 1;
  ad.version = "9.1.0";
  send(EncodeAnnounce(kTitle, ad));
  CHECK(joiner.Search(50ms).empty() && joiner.Snapshot().empty());
  CHECK(!joiner.Find(ad.session_id) && !joiner.FindByAddress(kLoopback));
  const auto others = joiner.OtherVersions();
  CHECK(others.size() == 1 && others[0].ad.version == "9.1.0" &&
        others[0].ad.host_name == ad.host_name);
  // Its players do not become ours either.
  XnAddr address{};
  address.fill(0x33);
  joiner.gate().Open("");
  Message ask;
  ask.instance = 5, ask.nonce = 6, ask.xnaddr = address;
  auto packet = EncodeJoin(kTitle, ask);
  packet[15] ^= 0x80;  // the rules
  const auto sent = joiner.stats().sent;
  send(packet);
  CHECK(joiner.stats().sent == sent && !joiner.gate().Find(kLoopback));

  // Another version with the same rules is a match like any other.
  SessionAd same = SampleAd();
  same.session_id[0] ^= 0xFF;
  same.version = "2.0.1";
  send(EncodeAnnounce(kTitle, same));
  CHECK(joiner.Search(10s, 1).size() == 1 && joiner.Find(same.session_id).has_value());
  CHECK(joiner.OtherVersions().size() == 1);
  send(EncodeLeave(kTitle, ad.instance, ad.session_id));
  CHECK(joiner.OtherVersions().empty());
  joiner.Stop();
  CloseSock(host);
}

// The host's game is gone and another player hosts the match on, under a new id.
void TestTakeover() {
  // A new match: the host's own address, and an id and key nobody has used.
  XnAddr address{};
  for (uint8_t i = 0; i < kXnAddrSize; ++i) address[i] = uint8_t(i + 1);
  const SessionInfo info = NewSessionInfo(address), next = NewSessionInfo(address);
  CHECK(info[0] == 0x80 && next[0] == 0x80);  // XNKID_ONLINE_PEER
  CHECK(std::equal(address.begin(), address.end(), info.begin() + 8));
  CHECK(!std::equal(info.begin(), info.begin() + 8, next.begin()));
  CHECK(!std::equal(info.begin() + 44, info.end(), next.begin() + 44));

  Discovery::Options options = LoopbackOptions();
  options.expiry = 2s;
  Discovery watcher;
  std::string error;
  CHECK(watcher.Start(options, &error));
  Sock host = UdpSocket(0, kLoopback), second = UdpSocket(0, kLoopback + 1),
       third = UdpSocket(0, kLoopback + 2);
  auto send = [&](Sock from, const std::vector<uint8_t>& packet) {
    SendUdp(from, kLoopback, watcher.port(), packet.data(), packet.size());
    CHECK(Handled(watcher, from));
  };
  auto ad_for = [&](const SessionInfo& match, uint64_t instance) {
    SessionAd ad = SampleAd();
    ad.instance = instance;
    std::copy_n(match.begin(), 8, ad.session_id.begin());
    std::copy_n(match.begin() + 44, 16, ad.key.begin());
    return ad;
  };
  const SessionAd old_ad = ad_for(info, 11), new_ad = ad_for(next, 22),
                  other_ad = ad_for(NewSessionInfo(address), 33);
  const auto old_announce = EncodeAnnounce(kTitle, old_ad);
  const auto new_announce = EncodeAnnounce(kTitle, new_ad);
  auto listed_at = [&](const SessionAd& ad, uint32_t source) {
    const auto s = watcher.Find(ad.session_id);
    return s && s->source == source && s->ad.key == ad.key &&
           s->ad.host_xnaddr[3] == uint8_t(source);  // players connect there
  };
  send(host, old_announce);
  CHECK(listed_at(old_ad, kLoopback));

  // The new host is listed at once, at its own address, while the old entry is still
  // there; and it can't end that entry, which is the old host's.
  send(second, new_announce);
  CHECK(listed_at(new_ad, kLoopback + 1) && listed_at(old_ad, kLoopback));
  send(second, EncodeLeave(kTitle, old_ad.instance, old_ad.session_id));
  CHECK(listed_at(old_ad, kLoopback));

  // An old host that was only cut off for a while has no say in the new match.
  send(host, old_announce);
  send(host, EncodeAnnounce(kTitle, new_ad));
  send(host, EncodeLeave(kTitle, new_ad.instance, new_ad.session_id));
  CHECK(listed_at(new_ad, kLoopback + 1));

  // Two players cut off from each other may both take over: two matches, not one that
  // jumps between them.
  send(third, EncodeAnnounce(kTitle, other_ad));
  CHECK(listed_at(new_ad, kLoopback + 1) && listed_at(other_ad, kLoopback + 2));
  CHECK(watcher.Snapshot().size() == 3);

  // The old entry expires, the match of the new host stays.
  CHECK(WaitFor([&] {
    SendUdp(second, kLoopback, watcher.port(), new_announce.data(), new_announce.size());
    return !watcher.Find(old_ad.session_id);
  }));
  CHECK(listed_at(new_ad, kLoopback + 1));

  watcher.Stop();
  CloseSock(host);
  CloseSock(second);
  CloseSock(third);

  // The same with real players: a joiner that turns host is found by a new game.
  Discovery survivor, fresh;
  Discovery::Options at_second = LoopbackOptions();
  at_second.bind_address = kLoopback + 1;
  CHECK(survivor.Start(at_second, &error));
  Discovery::Options searching = LoopbackOptions();
  CHECK(fresh.Start(searching, &error));
  fresh.Look(kLoopback + 1, survivor.port());
  CHECK(fresh.Search(200ms).empty());
  survivor.Advertise(new_ad);
  const auto found = fresh.Search(10s, 1);
  CHECK(found.size() == 1 && found[0].source == kLoopback + 1 &&
        found[0].ad.session_id == new_ad.session_id && found[0].ad.key == new_ad.key);
  survivor.Stop();
  fresh.Stop();
}

// --- who gets in -------------------------------------------------------------------

using Clock = Gate::Clock;

XnAddr AddressOf(uint8_t identity) {
  XnAddr x{};
  x[31] = identity;
  return x;
}

// Asks like a real game: first without a token, then with the one it was given.
Answer Knock(Gate& gate, uint32_t ip, const std::string& code, Clock::time_point now, uint8_t identity = 1) {
  uint64_t token = 0;
  const auto first = gate.Ask(ip, 36000, &token, code, AddressOf(identity), now);
  return first == Answer::kToken ? gate.Ask(ip, 36000, &token, code, AddressOf(identity), now) : first;
}

void TestGate() {
  const uint32_t friend_ip = *ParseAddress("192.168.1.20"), vpn = *ParseAddress("26.1.2.3"),
                 other = *ParseAddress("203.0.113.9");
  auto now = Clock::now();
  Gate gate;
  // No match, nobody gets in.
  CHECK(Knock(gate, friend_ip, "", now) == Answer::kClosed && !gate.Inside(friend_ip, now));

  // A lobby without a code: from any address, but not without having asked.
  gate.Open("");
  CHECK(!gate.Inside(friend_ip, now) && !gate.Inside(vpn, now));
  CHECK(Knock(gate, friend_ip, "", now) == Answer::kWelcome && gate.Inside(friend_ip, now));
  CHECK(Knock(gate, vpn, "K7MPXQ", now, 2) == Answer::kWelcome && gate.Inside(vpn, now));
  CHECK(gate.Find(vpn) == AddressOf(2) && gate.Locate(2) == vpn && !gate.Locate(3));
  CHECK(!gate.Inside(other, now));

  // An address that never answers (a made-up sender) stays out, and so does a token that
  // was given to another address or port, or long ago.
  uint64_t token = 0;
  CHECK(gate.Ask(other, 36000, &token, "", {}, now) == Answer::kToken && token);
  for (uint32_t i = 0; i < 1000; ++i) {
    uint64_t made_up = i + 1;
    CHECK(gate.Ask(other + i, 36000, &made_up, "", {}, now) == Answer::kToken);
  }
  uint64_t copy = token;
  CHECK(gate.Ask(other + 1, 36000, &copy, "", {}, now) == Answer::kToken);
  copy = token;
  CHECK(gate.Ask(other, 36001, &copy, "", {}, now) == Answer::kToken);
  copy = token;
  CHECK(gate.Ask(other, 36000, &copy, "", {}, now + 61s) == Answer::kToken);
  CHECK(!gate.Inside(other, now) && !gate.Inside(other + 1, now));
  CHECK(gate.Inside(friend_ip, now) && gate.Inside(vpn, now));
  copy = token;
  CHECK(gate.Ask(other, 36000, &copy, "", {}, now) == Answer::kWelcome);

  // The next match has a code, and everybody has to ask again.
  const std::string code = "K7MPXQ";
  gate.Open(code);
  CHECK(gate.code() == code && !gate.Inside(friend_ip, now) && !gate.Inside(other, now));
  CHECK(Knock(gate, friend_ip, "", now) == Answer::kNeedsCode && !gate.Inside(friend_ip, now));
  CHECK(Knock(gate, friend_ip, "K7MPXR", now) == Answer::kWrongCode && !gate.Inside(friend_ip, now));
  CHECK(Knock(gate, friend_ip, code, now) == Answer::kWelcome && gate.Inside(friend_ip, now));
  // The right code does not help without the token.
  token = 0;
  CHECK(gate.Ask(vpn, 36000, &token, code, {}, now) == Answer::kToken && !gate.Inside(vpn, now));
  // Whoever is inside and comes back with a wrong code or none is out.
  CHECK(Knock(gate, friend_ip, "WWWWWW", now) == Answer::kWrongCode && !gate.Inside(friend_ip, now));
  CHECK(Knock(gate, friend_ip, code, now) == Answer::kWelcome);
  CHECK(Knock(gate, friend_ip, "", now) == Answer::kNeedsCode && !gate.Inside(friend_ip, now));
  CHECK(Knock(gate, friend_ip, code, now, 7) == Answer::kWelcome && gate.Find(friend_ip) == AddressOf(7));

  // The match is over: nobody new, and the players may still say goodbye.
  gate.Close();
  CHECK(Knock(gate, vpn, code, now) == Answer::kClosed && gate.Inside(friend_ip, now));
  gate.Reset();
  CHECK(!gate.Inside(friend_ip, now) && gate.code().empty());
}

void TestGuessing() {
  const std::string code = "K7MPXQ";
  const uint32_t guesser = *ParseAddress("192.168.1.66"), friend_ip = *ParseAddress("192.168.1.20");
  auto now = Clock::now();
  Gate gate;
  gate.Open(code);
  CHECK(Knock(gate, friend_ip, code, now) == Answer::kWelcome);
  // Five wrong ones, then it has to wait, whatever it sends: also the right one is refused,
  // or the answer would show which it was.
  for (int i = 0; i < Gate::kGuesses; ++i) CHECK(Knock(gate, guesser, "WWWWWW", now) == Answer::kWrongCode);
  CHECK(Knock(gate, guesser, "WWWWWW", now) == Answer::kTooMany);
  CHECK(Knock(gate, guesser, code, now) == Answer::kTooMany && !gate.Inside(guesser, now));
  // Another match does not start the count again.
  gate.Open(code);
  CHECK(Knock(gate, guesser, code, now) == Answer::kTooMany);
  // One more after a while, and a player who only mistyped gets in.
  now += Gate::kNextGuess;
  CHECK(Knock(gate, guesser, "WWWWWX", now) == Answer::kWrongCode);
  CHECK(Knock(gate, guesser, "WWWWWX", now) == Answer::kTooMany);
  now += Gate::kNextGuess;
  CHECK(Knock(gate, guesser, code, now) == Answer::kWelcome && gate.Inside(guesser, now));

  // Many addresses together: few guesses each, and few altogether.
  now += 1h;
  CHECK(Knock(gate, friend_ip, code, now) == Answer::kWelcome);
  int tried = 0;
  for (uint32_t ip = 0; ip < 500; ++ip)
    for (int i = 0; i < 3; ++i) tried += Knock(gate, 0x1A000001 + ip, "WWWWWW", now) == Answer::kWrongCode;
  CHECK(tried == Gate::kGuessesAltogether);
  tried = 0;
  for (uint32_t s = 0; s < 3600; ++s)
    for (uint32_t i = 0; i < 4; ++i)
      tried += Knock(gate, 0x1A000001 + s * 4 + i, "WWWWWW", now + std::chrono::seconds(s)) == Answer::kWrongCode;
  CHECK(tried >= 1100 && tried <= 1200);  // one every 3 s: ages for 800 million codes
  // Those who are in are not held up by it.
  CHECK(gate.Inside(friend_ip, now) && Knock(gate, friend_ip, code, now) == Answer::kWelcome);

  // A crowd cannot push out a player who is heard from; only a silent place is given away.
  Gate open;
  open.Open("");
  for (uint32_t i = 0; i < Gate::kMaxInside; ++i)
    CHECK(Knock(open, 0x1A000001 + i, "", now) == Answer::kWelcome);
  CHECK(Knock(open, friend_ip, "", now) == Answer::kFull);
  now += Gate::kIdle;
  for (uint32_t i = 1; i < Gate::kMaxInside; ++i) CHECK(open.Inside(0x1A000001 + i, now));
  CHECK(Knock(open, friend_ip, "", now) == Answer::kWelcome && Knock(open, guesser, "", now) == Answer::kFull);
  for (uint32_t i = 1; i < Gate::kMaxInside; ++i) CHECK(open.Inside(0x1A000001 + i, now));
  CHECK(!open.Inside(0x1A000001, now));
}

// Four games on one computer, each at its own loopback address: the host, two players and
// somebody without the code. Then the host goes and a player hosts on.
void TestJoining() {
  const std::string code = NewLobbyCode();
  Discovery host, second, third, stranger;
  Discovery* all[] = {&host, &second, &third, &stranger};
  std::string error;
  for (uint32_t i = 0; i < 4; ++i) {
    auto o = LoopbackOptions();
    o.bind_address = kLoopback + 10 + i;
    CHECK(all[i]->Start(o, &error));
    all[i]->SetLocalXnAddr(AddressOf(uint8_t(i + 1)));
  }
  auto at = [](uint32_t i) { return kLoopback + 10 + i; };
  auto inside = [&](Discovery& d, uint32_t i) { return d.gate().Inside(at(i), Clock::now()); };
  auto ask = [&](Discovery& from, uint32_t to, const std::string& with) {
    from.Ask(at(to), with, all[to]->port());
    return from.WaitAnswer(at(to), 10s);
  };

  // No match there yet. The game keeps asking for a while, so it may open meanwhile.
  second.Ask(at(0), code, host.port());
  CHECK(!second.WaitAnswer(at(0), 0ms) || second.WaitAnswer(at(0), 0ms) == Answer::kClosed);
  host.gate().Open(code);
  CHECK(second.WaitAnswer(at(0), 10s) == Answer::kWelcome);
  // Both sides let each other in and know the other's XNet address, pinned to the sender.
  CHECK(inside(host, 1) && inside(second, 0));
  const auto known = host.gate().Find(at(1));
  CHECK(known && (*known)[31] == 2 && (*known)[0] == 127 && (*known)[3] == 12 && (*known)[19] == 12);
  CHECK(host.gate().Locate(2) == at(1) && second.gate().Locate(1) == at(0));
  CHECK(second.SeenAs(at(0)) == at(1));

  SessionAd ad = SampleAd();
  ad.locked = true;
  host.Advertise(ad);
  stranger.Look(at(0), host.port());
  const auto found = stranger.Search(10s, 1);
  CHECK(found.size() == 1 && found[0].ad.locked);

  // Without the code or with a wrong one, nothing of that address passes, on either side.
  CHECK(ask(stranger, 0, "") == Answer::kNeedsCode && !inside(host, 3) && !inside(stranger, 0));
  CHECK(ask(stranger, 0, code == "WWWWWW" ? "XXXXXX" : "WWWWWW") == Answer::kWrongCode);
  CHECK(!inside(host, 3) && !inside(stranger, 0) && !host.gate().Find(at(3)));
  // Nor by the way of a player who is no host.
  second.gate().Open(code);
  CHECK(ask(stranger, 1, "") == Answer::kNeedsCode && !inside(second, 3));

  // The players among each other: the same question, the same code.
  third.gate().Open(code);
  CHECK(ask(third, 0, code) == Answer::kWelcome && ask(second, 0, code) == Answer::kWelcome);
  CHECK(ask(third, 1, code) == Answer::kWelcome && inside(second, 2) && inside(third, 1));

  // Host takeover: the second player hosts on, under a new id and with the same code. The
  // third stays in, a new player needs the code there, and the stranger still has none.
  host.Stop();
  SessionAd next = SampleAd();
  next.session_id[0] ^= 0xFF;
  next.locked = !second.gate().code().empty();
  second.Advertise(next);
  stranger.Look(at(1), second.port());
  CHECK(WaitFor([&] { const auto s = stranger.Find(next.session_id); return s && s->ad.locked; }));
  CHECK(inside(second, 2) && inside(third, 1));
  CHECK(ask(stranger, 1, "") == Answer::kNeedsCode && !inside(second, 3));
  CHECK(ask(stranger, 1, code) == Answer::kWelcome && inside(second, 3));

  // Nobody there: no answer.
  third.Ask(at(9), code, 47301);
  CHECK(!third.WaitAnswer(at(9), 300ms));
  // A welcome nobody asked for, or with a wrong number, lets nobody in.
  Sock liar = UdpSocket(0, at(9));
  Message fake;
  fake.instance = 9, fake.nonce = 1, fake.answer = Answer::kWelcome;
  const auto welcome = EncodeAnswer(kTitle, fake);
  for (int i = 0; i < 5; ++i) SendUdp(liar, at(2), third.port(), welcome.data(), welcome.size());
  const auto before = third.stats().rejected_malformed;
  SendUdp(liar, at(2), third.port(), "x", 1);
  CHECK(WaitFor([&] { return third.stats().rejected_malformed > before; }));
  CHECK(!inside(third, 9));
  CloseSock(liar);
  for (auto* d : {&second, &third, &stranger}) d->Stop();
  CHECK(!inside(second, 2));
}

// Addresses from outside, as on a VPN or with a port opened on the router. The answers go
// nowhere: the socket is bound to this computer.
void TestUnknownAddresses() {
  Discovery d;
  std::string error;
  auto o = LoopbackOptions();
  o.bind_address = kLoopback;
  CHECK(d.Start(o, &error));
  const uint32_t outside = *ParseAddress("203.0.113.0");
  auto receive = [&](const std::vector<uint8_t>& p, uint32_t from) { d.Handle(p.data(), p.size(), from, 36000); };
  auto ad = [](uint32_t i) {
    SessionAd a = SampleAd();
    a.instance = 0x1000 + i;
    a.session_id[6] = uint8_t(i >> 8), a.session_id[7] = uint8_t(i);
    return a;
  };
  // Matches nobody asked for are not listed; the one of the typed address is.
  for (uint32_t i = 0; i < 200; ++i) receive(EncodeAnnounce(kTitle, ad(i)), outside + i);
  CHECK(d.Snapshot().empty() && d.stats().rejected_source == 200);
  d.Look(outside + 7);
  receive(EncodeAnnounce(kTitle, ad(7)), outside + 7);
  receive(EncodeAnnounce(kTitle, ad(8)), outside + 8);
  CHECK(d.Snapshot().size() == 1 && d.FindByAddress(outside + 7));
  receive(EncodeLeave(kTitle, ad(7).instance, ad(7).session_id), outside + 7);
  // Also when the list is full of others.
  for (uint32_t i = 0; i < kMaxSessions + 20; ++i) receive(EncodeAnnounce(kTitle, ad(i + 300)), 0x0A000001 + i);
  CHECK(d.Snapshot().size() == kMaxSessions);
  receive(EncodeAnnounce(kTitle, ad(7)), outside + 7);
  CHECK(d.Snapshot().size() == kMaxSessions && d.FindByAddress(outside + 7));

  // A host lets a player from any address in, after it has shown that it is there.
  d.gate().Open("");
  Message join;
  join.instance = 5, join.nonce = 6;
  for (uint32_t i = 0; i < 100; ++i) receive(EncodeJoin(kTitle, join), outside + i);
  for (uint32_t i = 0; i < 100; ++i) CHECK(!d.gate().Inside(outside + i, Clock::now()));
  CHECK(Knock(d.gate(), outside + 1, "", Clock::now()) == Answer::kWelcome);
  CHECK(d.gate().Inside(outside + 1, Clock::now()));
  d.Stop();
}

// --- two machines ------------------------------------------------------------------

Discovery::Options NetworkOptions(uint16_t base) {
  Discovery::Options o;
  o.port = base;
  o.title_id = kTitle;
  return o;
}

int RunHost(uint16_t base) {
  const uint32_t self = PickLocalAddress("");
  std::printf("host: %s, discovery UDP %u, game UDP %u\n", AddressToString(self).c_str(), base,
              PortMap{base}.ToHost(1000));
  Discovery d;
  std::string error;
  if (!d.Start(NetworkOptions(base), &error)) {
    std::printf("FAIL host: %s\n", error.c_str());
    return 1;
  }
  SessionAd ad = SampleAd();
  RandomBytes(ad.session_id.data(), ad.session_id.size());
  ad.host_name = "LAN test host";
  ad.locked = true;
  d.gate().Open("K7MPXQ");
  d.Advertise(ad);
  PortMap map{base};
  Sock game = UdpSocket(map.ToHost(1000));
  std::vector<uint8_t> buf;
  bool ok = false;
  for (int i = 0; i < 60; ++i) {  // wait up to ~2 minutes for the joiner
    uint32_t ip = 0;
    uint16_t port = 0;
    const int got = RecvUdp(game, buf, &ip, &port);
    if (got <= 0) {
      if (ok) break;  // the joiner has its answer
      continue;
    }
    if (!d.gate().Inside(ip, std::chrono::steady_clock::now())) {
      std::printf("host: dropped datagram from %s, which was not let in\n", AddressToString(ip).c_str());
      continue;
    }
    std::printf("host: %d bytes from %s:%u \"%.*s\"\n", got, AddressToString(ip).c_str(), port,
                got, reinterpret_cast<char*>(buf.data()));
    const std::string reply = "host->joiner data";
    SendUdp(game, ip, port, reply.data(), reply.size());
    ok = true;
  }
  std::printf("host: leaving the session\n");
  d.Unadvertise(ad.session_id);
  std::this_thread::sleep_for(500ms);
  CloseSock(game);
  const auto s = d.stats();
  std::printf("host stats: received %llu accepted %llu bad-source %llu malformed %llu sent %llu\n",
              (unsigned long long)s.received, (unsigned long long)s.accepted,
              (unsigned long long)s.rejected_source, (unsigned long long)s.rejected_malformed,
              (unsigned long long)s.sent);
  d.Stop();
  std::printf(ok ? "PASS host\n" : "FAIL host: no joiner\n");
  return ok ? 0 : 1;
}

int RunJoin(uint16_t base, int argc, char** argv) {
  Discovery d;
  std::string error;
  if (!d.Start(NetworkOptions(base), &error)) {
    std::printf("FAIL join: %s\n", error.c_str());
    return 1;
  }
  if (argc > 3)
    if (auto ip = ParseAddress(argv[3])) d.Look(*ip);
  std::optional<RemoteSession> host;
  for (int i = 0; i < 30 && !host; ++i) {
    auto found = d.Search(2000ms, 1);
    if (!found.empty()) host = found.front();
  }
  if (!host) {
    std::printf("FAIL join: no session found\n");
    return 1;
  }
  std::printf("join: found \"%s\" at %s (%zu QoS bytes)\n", host->ad.host_name.c_str(),
              AddressToString(host->source).c_str(), host->ad.qos.size());
  PortMap map{base};
  Sock game = UdpSocket(map.ToHost(1000));
  d.Ask(host->source, "WWWWWW");
  const bool refused = d.WaitAnswer(host->source, 5s) == Answer::kWrongCode;
  d.Ask(host->source, "K7MPXQ");
  const bool welcome = d.WaitAnswer(host->source, 5s) == Answer::kWelcome;
  std::printf("join: wrong code %s, right code %s\n", refused ? "refused" : "NOT refused",
              welcome ? "welcome" : "NOT welcome");
  const std::string hello = "joiner->host data";
  std::vector<uint8_t> buf;
  bool data_ok = false;
  for (int i = 0; i < 5 && !data_ok; ++i) {  // again when a bad network lost one
    uint32_t ip = 0;
    SendUdp(game, host->source, map.ToHost(1000), hello.data(), hello.size());
    data_ok = RecvUdp(game, buf, &ip, nullptr) > 0 && ip == host->source;
  }
  std::printf("join: %s\n", data_ok ? "got the host's reply" : "no reply from the host");
  // LEAVE ends it at once; a killed host or a lost LEAVE when the entry expires (4 s).
  const auto waiting = std::chrono::steady_clock::now();
  const bool left = WaitFor([&] { return !d.Find(host->ad.session_id); }, 15s);
  std::printf("join: %s after %.1f s\n", left ? "session gone" : "session still listed",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - waiting).count());
  CloseSock(game);
  d.Stop();
  const bool ok = refused && welcome && data_ok && left;
  std::printf(ok ? "PASS join\n" : "FAIL join\n");
  return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  if (argc > 1) {
    const std::string mode = argv[1];
    const int base = argc > 2 ? std::atoi(argv[2]) : 36000;
    if (!IsUsableBasePort(base)) {
      std::printf("bad port %d\n", base);
      return 2;
    }
    if (mode == "host") return RunHost(uint16_t(base));
    if (mode == "join") return RunJoin(uint16_t(base), argc, argv);
    std::printf("usage: %s [host|join [port [peer-ip]]]\n", argv[0]);
    return 2;
  }
  TestAddresses();
  TestTypedAddress();
  TestCodes();
  TestPorts();
  TestRoundTrip();
  TestMalformed();
  TestReceiveNow();
  TestTwoReaders();
  TestLoopback();
  TestOnlyTheHostChangesASession();
  TestOtherRules();
  TestTakeover();
  TestGate();
  TestGuessing();
  TestJoining();
  TestUnknownAddresses();
  std::printf("local address: %s\n", AddressToString(PickLocalAddress("")).c_str());
  std::printf("%d checks, %d failed\n", g_checks, g_failures);
  return g_failures ? 1 : 0;
}
