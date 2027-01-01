#include "ht_lan_transport.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <random>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace ht::lan {

uint64_t IdentityOf(const XnAddr& x) {
  uint64_t id = 0;
  for (size_t i = 24; i < 32; ++i) id = id << 8 | x[i];
  return id;
}

namespace {

#if defined(_WIN32)
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
void CloseNative(NativeSocket s) { closesocket(s); }
bool StartSockets() {
  WSADATA data;
  return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
void StopSockets() { WSACleanup(); }
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;
void CloseNative(NativeSocket s) { close(s); }
bool StartSockets() { return true; }
void StopSockets() {}
#endif

NativeSocket Native(intptr_t s) { return static_cast<NativeSocket>(s); }

}  // namespace

int WaitReadable(intptr_t socket, int timeout_ms) {
#if defined(_WIN32)
  // Winsock's fd_set is a handle list, not a bit field: any handle value fits.
  fd_set read_set;
  FD_ZERO(&read_set);
  FD_SET(Native(socket), &read_set);
  timeval timeout{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
  return select(0, &read_set, nullptr, nullptr, &timeout);
#else
  // poll, not select: FD_SET on a descriptor >= FD_SETSIZE overflows the stack.
  pollfd p{Native(socket), POLLIN, 0};
  return poll(&p, 1, timeout_ms);
#endif
}

int ReceiveNow(intptr_t socket, void* buffer, size_t size, uint32_t* ip, uint16_t* port) {
  sockaddr_in from{};
  socklen_t from_len = sizeof(from);
#if defined(_WIN32)
  // Winsock has no MSG_DONTWAIT, and FIONBIO would change the socket for every other
  // call on it. So the readers take turns: none of them can wait for a packet that
  // another one took between the check and the receive.
  static std::mutex turn;
  std::lock_guard<std::mutex> lock(turn);
  const int ready = WaitReadable(socket, 0);
  if (ready <= 0) {
    if (ready == 0) WSASetLastError(WSAEWOULDBLOCK);
    return -1;
  }
  const int got = recvfrom(Native(socket), static_cast<char*>(buffer), int(size), 0,
                           reinterpret_cast<sockaddr*>(&from), &from_len);
#else
  const ssize_t got = recvfrom(Native(socket), buffer, size, MSG_DONTWAIT,
                               reinterpret_cast<sockaddr*>(&from), &from_len);
#endif
  if (got < 0) return -1;
  if (ip) *ip = ntohl(from.sin_addr.s_addr);
  if (port) *port = ntohs(from.sin_port);
  return int(got);
}

#if !defined(_WIN32)
bool SetNonBlocking(intptr_t socket, bool on) {
  int value = on ? 1 : 0;
  return ioctl(Native(socket), FIONBIO, &value) == 0;
}
#endif

namespace {

constexpr uint8_t kMagic[4] = {'H', 'T', 'L', 'N'};
// Fixed part of an ANNOUNCE payload, before the variable-length lists.
constexpr size_t kAnnounceFixed = 8 + 8 + 16 + kXnAddrSize + 4 * 7 + 8 + 1 + 1 + 2 + 1 + 1 + 1;
constexpr size_t kPropertySize = 4 + 1 + 8;
constexpr uint32_t kMaxSlots = 32;

class Writer {
 public:
  void U8(uint8_t v) { out_.push_back(v); }
  void U16(uint16_t v) { U8(uint8_t(v >> 8)), U8(uint8_t(v)); }
  void U32(uint32_t v) { U16(uint16_t(v >> 16)), U16(uint16_t(v)); }
  void U64(uint64_t v) { U32(uint32_t(v >> 32)), U32(uint32_t(v)); }
  void Bytes(const uint8_t* p, size_t n) { out_.insert(out_.end(), p, p + n); }
  std::vector<uint8_t>& data() { return out_; }

 private:
  std::vector<uint8_t> out_;
};

class Reader {
 public:
  Reader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
  bool ok() const { return ok_; }
  bool done() const { return ok_ && pos_ == n_; }
  uint8_t U8() { return Need(1) ? p_[pos_++] : 0; }
  uint16_t U16() {
    uint16_t hi = U8();
    return uint16_t(hi << 8 | U8());
  }
  uint32_t U32() {
    uint32_t hi = U16();
    return hi << 16 | U16();
  }
  uint64_t U64() {
    uint64_t hi = U32();
    return hi << 32 | U32();
  }
  bool Bytes(uint8_t* out, size_t n) {
    if (!Need(n)) return false;
    std::memcpy(out, p_ + pos_, n);
    pos_ += n;
    return true;
  }

 private:
  bool Need(size_t n) {
    if (!ok_ || n_ - pos_ < n) ok_ = false;
    return ok_;
  }
  const uint8_t* p_;
  size_t n_;
  size_t pos_ = 0;
  bool ok_ = true;
};

// Points an XNADDR received from `source` at `source` (ina, inaOnline and the SGADDR
// address), whatever the packet said.
void PinToSender(XnAddr& x, uint32_t source) {
  for (size_t at : {size_t(0), size_t(4), size_t(16)}) {
    x[at] = uint8_t(source >> 24);
    x[at + 1] = uint8_t(source >> 16);
    x[at + 2] = uint8_t(source >> 8);
    x[at + 3] = uint8_t(source);
  }
}

std::vector<uint8_t> Frame(uint32_t title_id, MessageType type, std::vector<uint8_t> payload,
                           uint16_t rules = kLanRules) {
  Writer w;
  w.Bytes(kMagic, 4);
  w.U8(kProtocolVersion);
  w.U8(uint8_t(type));
  w.U16(0);
  w.U32(title_id);
  w.U16(uint16_t(payload.size()));
  w.U16(rules);
  w.Bytes(payload.data(), payload.size());
  return std::move(w.data());
}

bool Printable(const std::string& s, size_t most) {
  return s.size() <= most &&
         std::all_of(s.begin(), s.end(), [](char c) { return c >= 0x20 && c <= 0x7E; });
}

bool SameRules(const RemoteSession& s) { return s.ad.rules == kLanRules; }

// Without 0, 1, I, L and O, which are easily mistaken for each other. In the game's headings 5 looks like S, and 8 and 2
// nearly like B and Z: codes have the letters.
constexpr char kCodeLetters[] = "34679ABCDEFGHJKMNPQRSTUVWXYZ";
constexpr size_t kCodeLetterCount = sizeof(kCodeLetters) - 1;

bool IsLobbyCode(const std::string& s) {
  return s.size() == kCodeLength && s.find_first_not_of(kCodeLetters) == std::string::npos;
}

// SipHash-2-4 of three words.
uint64_t Sip(const uint64_t key[2], const std::array<uint64_t, 3>& words) {
  auto turn = [](uint64_t v, int by) { return v << by | v >> (64 - by); };
  uint64_t a = key[0] ^ 0x736f6d6570736575ull, b = key[1] ^ 0x646f72616e646f6dull,
           c = key[0] ^ 0x6c7967656e657261ull, d = key[1] ^ 0x7465646279746573ull;
  auto round = [&] {
    a += b, b = turn(b, 13) ^ a, a = turn(a, 32);
    c += d, d = turn(d, 16) ^ c;
    a += d, d = turn(d, 21) ^ a;
    c += b, b = turn(b, 17) ^ c, c = turn(c, 32);
  };
  auto take = [&](uint64_t word) { d ^= word, round(), round(), a ^= word; };
  for (uint64_t word : words) take(word);
  take(uint64_t(words.size() * 8) << 56);
  c ^= 0xFF;
  for (int i = 0; i < 4; ++i) round();
  return a ^ b ^ c ^ d;
}

}  // namespace

uint64_t RandomU64() {
  thread_local std::random_device device;
  return uint64_t(device()) << 32 | device();
}

void RandomBytes(uint8_t* out, size_t size) {
  for (size_t i = 0; i < size; i += 8) {
    const uint64_t v = RandomU64();
    std::memcpy(out + i, &v, std::min<size_t>(8, size - i));
  }
}

// --- Addresses -------------------------------------------------------------------

bool IsPrivateAddress(uint32_t ip) {
  const uint8_t a = uint8_t(ip >> 24), b = uint8_t(ip >> 16);
  return a == 10 || a == 127 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) ||
         (a == 169 && b == 254);
}

std::string AddressToString(uint32_t ip) {
  return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 0xFF) + "." +
         std::to_string((ip >> 8) & 0xFF) + "." + std::to_string(ip & 0xFF);
}

std::optional<uint32_t> ParseAddress(const std::string& text) {
  uint32_t ip = 0;
  size_t pos = 0;
  for (int part = 0; part < 4; ++part) {
    if (part && (pos >= text.size() || text[pos++] != '.')) return std::nullopt;
    size_t digits = 0;
    uint32_t value = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9' && digits < 3) {
      value = value * 10 + uint32_t(text[pos++] - '0');
      ++digits;
    }
    if (!digits || value > 255) return std::nullopt;
    ip = ip << 8 | value;
  }
  if (pos != text.size()) return std::nullopt;
  return ip;
}

std::string CheckPeerAddress(const std::string& text, uint32_t* ip) {
  if (text.empty()) return "Type an address first.";
  const auto colons = std::count(text.begin(), text.end(), ':');
  if (colons > 1) return "Only IPv4 addresses are supported.";
  if (colons == 1) return "Leave out the port: everyone uses the same ht_lan_port.";
  if (std::any_of(text.begin(), text.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
      }))
    return "Use an IPv4 address; names are not supported.";
  const auto parsed = ParseAddress(text);
  if (!parsed) return "Not an IPv4 address (like 192.168.1.20).";
  // 0/8 means "this network"; 224 and up are multicast, reserved and broadcast.
  if ((*parsed >> 24) == 0 || (*parsed >> 24) >= 224) return "That address cannot be a player.";
  if (ip) *ip = *parsed;
  return {};
}

std::vector<Interface> LocalInterfaces() {
  std::vector<Interface> result;
#if defined(_WIN32)
  ULONG size = 16 * 1024;
  std::vector<uint8_t> buffer;
  ULONG status = ERROR_BUFFER_OVERFLOW;
  for (int tries = 0; tries < 3 && status == ERROR_BUFFER_OVERFLOW; ++tries) {
    buffer.resize(size);
    status = GetAdaptersAddresses(AF_INET,
                                  GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                      GAA_FLAG_SKIP_DNS_SERVER,
                                  nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),
                                  &size);
  }
  if (status != NO_ERROR) return result;
  for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); adapter;
       adapter = adapter->Next) {
    if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
      continue;
    for (auto* u = adapter->FirstUnicastAddress; u; u = u->Next) {
      if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
      const uint32_t ip =
          ntohl(reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
      const uint8_t prefix = std::min<uint8_t>(u->OnLinkPrefixLength, 32);
      const uint32_t mask = prefix ? 0xFFFFFFFFu << (32 - prefix) : 0;
      result.push_back({ip, ip | ~mask, mask});
    }
  }
#else
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) return result;
  for (ifaddrs* it = list; it; it = it->ifa_next) {
    if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET) continue;
    if (!(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
    const uint32_t ip = ntohl(reinterpret_cast<sockaddr_in*>(it->ifa_addr)->sin_addr.s_addr);
    uint32_t mask = 0xFFFFFF00u;
    if (it->ifa_netmask)
      mask = ntohl(reinterpret_cast<sockaddr_in*>(it->ifa_netmask)->sin_addr.s_addr);
    result.push_back({ip, ip | ~mask, mask});
  }
  freeifaddrs(list);
#endif
  return result;
}

uint32_t PickLocalAddress(const std::string& preferred) {
  if (auto ip = ParseAddress(preferred)) return *ip;
  // The source address the OS would use for the default route. A UDP connect sends
  // nothing; it only selects a route.
  uint32_t routed = 0;
  if (StartSockets()) {
    NativeSocket s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != kInvalidSocket) {
      sockaddr_in to{};
      to.sin_family = AF_INET;
      to.sin_port = htons(9);
      to.sin_addr.s_addr = htonl(0x08080808);
      sockaddr_in local{};
      socklen_t len = sizeof(local);
      if (connect(s, reinterpret_cast<sockaddr*>(&to), sizeof(to)) == 0 &&
          getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0)
        routed = ntohl(local.sin_addr.s_addr);
      CloseNative(s);
    }
    StopSockets();
  }
  const auto interfaces = LocalInterfaces();
  for (const auto& i : interfaces)
    if (i.address == routed && IsPrivateAddress(routed)) return routed;
  for (const auto& i : interfaces)
    if (IsPrivateAddress(i.address)) return i.address;
  return 0x7F000001;
}

// --- Ports -----------------------------------------------------------------------

uint16_t PortMap::ToHost(uint16_t guest) const {
  if (guest >= kGuestFirst && guest < kGuestFirst + kGamePorts)
    return uint16_t(base + 1 + (guest - kGuestFirst));
  return guest;
}

uint16_t PortMap::ToGuest(uint16_t host) const {
  if (host > base && host <= base + kGamePorts) return uint16_t(kGuestFirst + (host - base - 1));
  return host;
}

bool IsUsableBasePort(int base) { return base >= 1024 && base + PortMap::kGamePorts <= 65535; }

// --- Wire format -----------------------------------------------------------------

SessionInfo NewSessionInfo(const XnAddr& host) {
  SessionInfo info;
  RandomBytes(info.data(), info.size());
  info[0] = 0x80;  // XNKID_ONLINE_PEER
  std::copy(host.begin(), host.end(), info.begin() + 8);
  return info;
}

std::vector<uint8_t> EncodeQuery(uint32_t title_id, uint64_t instance) {
  Writer w;
  w.U64(instance);
  w.data().resize(kMaxDatagram - kHeaderSize);
  return Frame(title_id, MessageType::kQuery, std::move(w.data()));
}

std::vector<uint8_t> EncodeLeave(uint32_t title_id, uint64_t instance, const SessionId& id) {
  Writer w;
  w.U64(instance);
  w.Bytes(id.data(), id.size());
  return Frame(title_id, MessageType::kLeave, std::move(w.data()));
}

std::vector<uint8_t> EncodeJoin(uint32_t title_id, const Message& join) {
  if (!join.code.empty() && !IsLobbyCode(join.code)) return {};
  Writer w;
  w.U64(join.instance);
  w.U64(join.nonce);
  w.U64(join.token);
  w.Bytes(join.xnaddr.data(), join.xnaddr.size());
  std::array<uint8_t, kCodeLength> code{};
  std::copy(join.code.begin(), join.code.end(), code.begin());
  w.Bytes(code.data(), code.size());
  return Frame(title_id, MessageType::kJoin, std::move(w.data()));
}

std::vector<uint8_t> EncodeAnswer(uint32_t title_id, const Message& answer) {
  Writer w;
  w.U64(answer.instance);
  w.U64(answer.nonce);
  w.U64(answer.token);
  w.Bytes(answer.xnaddr.data(), answer.xnaddr.size());
  w.U32(answer.seen);
  w.U8(uint8_t(answer.answer));
  return Frame(title_id, MessageType::kAnswer, std::move(w.data()));
}

std::string NewLobbyCode() {
  std::string code;
  // The rest of a division would favour some letters: numbers past the last full set are left out.
  constexpr uint64_t kFair = UINT64_MAX - UINT64_MAX % kCodeLetterCount;
  while (code.size() < kCodeLength)
    if (const uint64_t v = RandomU64(); v < kFair) code += kCodeLetters[v % kCodeLetterCount];
  return code;
}

std::string CleanLobbyCode(const std::string& typed) {
  std::string code;
  for (char c : typed)
    if (c != ' ' && c != '-')
      code += c >= 'a' && c <= 'z' ? char(c - 32) : c == '5' ? 'S' : c == '8' ? 'B' : c == '2' ? 'Z' : c;
  return IsLobbyCode(code) ? code : std::string();
}

std::vector<uint8_t> EncodeAnnounce(uint32_t title_id, const SessionAd& ad) {
  if (ad.contexts.size() > kMaxContexts || ad.properties.size() > kMaxProperties ||
      ad.qos.size() > kMaxQosData || !Printable(ad.host_name, kMaxHostName) ||
      !Printable(ad.version, kMaxVersion))
    return {};
  Writer w;
  w.U64(ad.instance);
  w.Bytes(ad.session_id.data(), ad.session_id.size());
  w.Bytes(ad.key.data(), ad.key.size());
  w.Bytes(ad.host_xnaddr.data(), ad.host_xnaddr.size());
  for (uint32_t v : {ad.flags, ad.game_type, ad.game_mode, ad.max_public, ad.max_private,
                     ad.filled_public, ad.filled_private})
    w.U32(v);
  w.U64(ad.host_xuid);
  w.U8(uint8_t(ad.contexts.size()));
  w.U8(uint8_t(ad.properties.size()));
  w.U16(uint16_t(ad.qos.size()));
  w.U8(uint8_t(ad.host_name.size()));
  w.U8(uint8_t(ad.version.size()));
  w.U8(ad.locked ? 1 : 0);
  for (const auto& [id, value] : ad.contexts) w.U32(id), w.U32(value);
  for (const auto& p : ad.properties) w.U32(p.id), w.U8(p.type), w.U64(p.value);
  w.Bytes(ad.qos.data(), ad.qos.size());
  w.Bytes(reinterpret_cast<const uint8_t*>(ad.version.data()), ad.version.size());
  w.Bytes(reinterpret_cast<const uint8_t*>(ad.host_name.data()), ad.host_name.size());
  auto packet = Frame(title_id, MessageType::kAnnounce, std::move(w.data()), ad.rules);
  if (packet.size() > kMaxDatagram) return {};
  return packet;
}

std::optional<Message> Decode(const uint8_t* data, size_t size, uint32_t title_id) {
  if (!data || size < kHeaderSize || size > kMaxDatagram) return std::nullopt;
  Reader r(data, size);
  uint8_t magic[4];
  r.Bytes(magic, 4);
  if (std::memcmp(magic, kMagic, 4) != 0) return std::nullopt;
  if (r.U8() != kProtocolVersion) return std::nullopt;
  const uint8_t type = r.U8();
  const uint16_t flags = r.U16();
  const uint32_t title = r.U32();
  const uint16_t payload = r.U16();
  const uint16_t rules = r.U16();
  if (flags || title != title_id || payload != size - kHeaderSize) return std::nullopt;

  Message m;
  m.rules = rules;
  m.instance = r.U64();
  switch (MessageType(type)) {
    case MessageType::kQuery:
      m.type = MessageType::kQuery;
      if (payload != kMaxDatagram - kHeaderSize) return std::nullopt;
      while (r.ok() && !r.done())
        if (r.U8()) return std::nullopt;
      break;
    case MessageType::kLeave:
      m.type = MessageType::kLeave;
      r.Bytes(m.session_id.data(), m.session_id.size());
      break;
    case MessageType::kJoin: {
      m.type = MessageType::kJoin;
      m.nonce = r.U64();
      m.token = r.U64();
      r.Bytes(m.xnaddr.data(), m.xnaddr.size());
      std::array<uint8_t, kCodeLength> code{};
      r.Bytes(code.data(), code.size());
      if (code != decltype(code){}) {
        m.code.assign(code.begin(), code.end());
        if (!IsLobbyCode(m.code)) return std::nullopt;
      }
      break;
    }
    case MessageType::kAnswer: {
      m.type = MessageType::kAnswer;
      m.nonce = r.U64();
      m.token = r.U64();
      r.Bytes(m.xnaddr.data(), m.xnaddr.size());
      m.seen = r.U32();
      const uint8_t answer = r.U8();
      if (answer < uint8_t(Answer::kToken) || answer > uint8_t(Answer::kClosed)) return std::nullopt;
      m.answer = Answer(answer);
      break;
    }
    case MessageType::kAnnounce: {
      if (payload < kAnnounceFixed) return std::nullopt;
      m.type = MessageType::kAnnounce;
      SessionAd& ad = m.ad;
      ad.instance = m.instance;
      ad.rules = m.rules;
      r.Bytes(ad.session_id.data(), ad.session_id.size());
      r.Bytes(ad.key.data(), ad.key.size());
      r.Bytes(ad.host_xnaddr.data(), ad.host_xnaddr.size());
      ad.flags = r.U32();
      ad.game_type = r.U32();
      ad.game_mode = r.U32();
      ad.max_public = r.U32();
      ad.max_private = r.U32();
      ad.filled_public = r.U32();
      ad.filled_private = r.U32();
      ad.host_xuid = r.U64();
      const size_t contexts = r.U8(), properties = r.U8(), qos = r.U16(), name = r.U8(),
                   version = r.U8(), locked = r.U8();
      if (locked > 1) return std::nullopt;
      ad.locked = locked;
      if (!r.ok() || contexts > kMaxContexts || properties > kMaxProperties ||
          qos > kMaxQosData || name > kMaxHostName || version > kMaxVersion)
        return std::nullopt;
      if (ad.max_public > kMaxSlots || ad.max_private > kMaxSlots ||
          ad.filled_public > ad.max_public || ad.filled_private > ad.max_private)
        return std::nullopt;
      if (payload !=
          kAnnounceFixed + contexts * 8 + properties * kPropertySize + qos + version + name)
        return std::nullopt;
      for (size_t i = 0; i < contexts; ++i) {
        const uint32_t id = r.U32();
        ad.contexts.emplace_back(id, r.U32());
      }
      for (size_t i = 0; i < properties; ++i) {
        Property p;
        p.id = r.U32();
        p.type = r.U8();
        p.value = r.U64();
        // Only plain numbers: text and binary values would carry a length and a
        // pointer into game memory chosen by the sender.
        if (!IsNumericPropertyType(p.type) || p.type != (p.id >> 28)) return std::nullopt;
        ad.properties.push_back(p);
      }
      ad.qos.resize(qos);
      r.Bytes(ad.qos.data(), qos);
      ad.version.resize(version);
      r.Bytes(reinterpret_cast<uint8_t*>(ad.version.data()), version);
      ad.host_name.resize(name);
      r.Bytes(reinterpret_cast<uint8_t*>(ad.host_name.data()), name);
      if (!Printable(ad.host_name, kMaxHostName) || !Printable(ad.version, kMaxVersion))
        return std::nullopt;
      break;
    }
    default:
      return std::nullopt;
  }
  if (!r.done() || !m.instance) return std::nullopt;
  return m;
}

// --- Gate ------------------------------------------------------------------------

Gate::Gate() : key_{RandomU64(), RandomU64()} {}

void Gate::Open(const std::string& code) {
  std::lock_guard<std::mutex> lock(mutex_);
  open_ = true;
  code_ = code;
  inside_.clear();
}

void Gate::Close() {
  std::lock_guard<std::mutex> lock(mutex_);
  open_ = false;
}

void Gate::Reset() {
  std::lock_guard<std::mutex> lock(mutex_);
  open_ = false;
  code_.clear();
  inside_.clear();
}

std::string Gate::code() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return code_;
}

uint64_t Gate::Token(uint32_t ip, uint16_t port, uint64_t period) const {
  return Sip(key_, {ip, port, period}) | 1;  // 0 is "none yet"
}

void Gate::Guesses::Settle(Clock::time_point now, std::chrono::seconds each) {
  used = std::max(0.0, used - std::chrono::duration<double>(now - when).count() / double(each.count()));
  when = now;
}

Gate::Guesses& Gate::Of(uint32_t ip, Clock::time_point now) {
  for (auto& g : guesses_) g.Settle(now, kNextGuess);
  for (auto& g : guesses_)
    if (g.ip == ip) return g;
  // Full: the one with the fewest wrong codes is forgotten. The limit for all of them stays.
  if (guesses_.size() >= kMaxPeers)
    guesses_.erase(std::min_element(guesses_.begin(), guesses_.end(),
                                    [](const auto& a, const auto& b) { return a.used < b.used; }));
  guesses_.push_back({ip, 0, now});
  return guesses_.back();
}

Answer Gate::Ask(uint32_t ip, uint16_t port, uint64_t* token, const std::string& code,
                 const XnAddr& xnaddr, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!open_) return Answer::kClosed;
  const uint64_t period =
      uint64_t(std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count()) / 30;
  if (*token != Token(ip, port, period) && *token != Token(ip, port, period - 1)) {
    *token = Token(ip, port, period);
    return Answer::kToken;
  }
  auto it = std::find_if(inside_.begin(), inside_.end(), [&](const auto& p) { return p.ip == ip; });
  if (!code_.empty()) {
    if (code != code_ && it != inside_.end()) it = inside_.erase(it), it = inside_.end();
    if (code.empty()) return Answer::kNeedsCode;
    if (it == inside_.end()) {
      // Out of guesses, the right code is refused too: the answer would tell it.
      Guesses& own = Of(ip, now);
      altogether_.Settle(now, kNextAltogether);
      if (own.used > kGuesses - 1 || altogether_.used > kGuessesAltogether - 1) return Answer::kTooMany;
      if (code != code_) {
        own.used += 1;
        altogether_.used += 1;
        return Answer::kWrongCode;
      }
    }
  }
  if (it != inside_.end()) {
    it->xnaddr = xnaddr;
    it->when = it->heard = now;
    return Answer::kWelcome;
  }
  if (inside_.size() >= kMaxInside) {
    // Only somebody who has been silent for long gives way, never a player of the race.
    auto quiet = std::min_element(inside_.begin(), inside_.end(),
                                  [](const auto& a, const auto& b) { return a.heard < b.heard; });
    if (now - quiet->heard < kIdle) return Answer::kFull;
    inside_.erase(quiet);
  }
  inside_.push_back({ip, xnaddr, now, now});
  return Answer::kWelcome;
}

void Gate::LetIn(uint32_t ip, const XnAddr& xnaddr, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::erase_if(inside_, [&](const auto& p) { return p.ip == ip; });
  if (inside_.size() >= kMaxInside)
    inside_.erase(std::min_element(inside_.begin(), inside_.end(),
                                   [](const auto& a, const auto& b) { return a.heard < b.heard; }));
  inside_.push_back({ip, xnaddr, now, now});
}

bool Gate::Inside(uint32_t ip, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& p : inside_)
    if (p.ip == ip) return p.heard = now, true;
  return false;
}

std::optional<XnAddr> Gate::Find(uint32_t ip, Clock::time_point* when) const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& p : inside_)
    if (p.ip == ip) {
      if (when) *when = p.when;
      return p.xnaddr;
    }
  return std::nullopt;
}

std::optional<uint32_t> Gate::Locate(uint64_t identity) const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& p : inside_)
    if (IdentityOf(p.xnaddr) == identity) return p.ip;
  return std::nullopt;
}

// --- Discovery -------------------------------------------------------------------

Discovery::~Discovery() { Stop(); }

bool Discovery::Start(const Options& options, std::string* error) {
  Stop();
  std::lock_guard<std::mutex> lock(mutex_);  // a search may still be on its way out
  options_ = options;
  if (!options_.instance) options_.instance = RandomU64() | 1;
  if (!StartSockets()) {
    if (error) *error = "socket startup failed";
    return false;
  }
  NativeSocket s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s == kInvalidSocket) {
    if (error) *error = "socket() failed";
    StopSockets();
    return false;
  }
  int on = 1;
  // Not for port 0: Linux may then pick a port another such socket already has.
  if (options_.port)
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&on), sizeof(on));
  setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on));
  sockaddr_in local{};
  local.sin_family = AF_INET;
  local.sin_port = htons(options_.port);
  local.sin_addr.s_addr = htonl(options_.bind_address ? options_.bind_address : INADDR_ANY);
  if (bind(s, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
    if (error) *error = "UDP port " + std::to_string(options_.port) + " is in use";
    CloseNative(s);
    StopSockets();
    return false;
  }
  if (!options_.port) {
    socklen_t local_len = sizeof(local);
    getsockname(s, reinterpret_cast<sockaddr*>(&local), &local_len);
    options_.port = ntohs(local.sin_port);
  }
  interfaces_ = LocalInterfaces();
  socket_ = intptr_t(s);
  running_ = true;
  thread_ = std::thread([this] { Run(); });
  return true;
}

void Discovery::Stop() {
  if (!running_.exchange(false)) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (advertised_) {
      // Tell searchers right away rather than letting the entry expire.
      const auto leave =
          EncodeLeave(options_.title_id, options_.instance, advertised_->session_id);
      advertised_.reset();
      Send(leave, std::nullopt);
    }
  }
  if (thread_.joinable()) thread_.join();
  std::lock_guard<std::mutex> lock(mutex_);
  CloseNative(Native(socket_));
  socket_ = -1;
  StopSockets();
  sessions_.clear();
  questions_.clear();
  replies_.clear();
  look_.reset();
  gate_.Reset();
  changed_.notify_all();
}

void Discovery::Send(const std::vector<uint8_t>& packet,
                     std::optional<std::pair<uint32_t, uint16_t>> to) {
  if (packet.empty() || socket_ == -1) return;
  auto send_one = [&](uint32_t ip, uint16_t port) {
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(port);
    dest.sin_addr.s_addr = htonl(ip);
    if (sendto(Native(socket_), reinterpret_cast<const char*>(packet.data()), int(packet.size()),
               0, reinterpret_cast<sockaddr*>(&dest), sizeof(dest)) >= 0)
      ++stats_.sent;
  };
  if (to) {
    send_one(to->first, to->second);
    return;
  }
  if (options_.broadcast) {
    // Every network, as the addresses of a VPN such as Radmin look like internet addresses.
    bool any = false;
    interfaces_ = LocalInterfaces();
    for (const auto& i : interfaces_) {
      if (i.broadcast == i.address || !i.mask) continue;
      send_one(i.broadcast, options_.port);
      any = true;
    }
    if (!any) send_one(0xFFFFFFFFu, options_.port);
  }
  if (look_) send_one(look_->first, look_->second);
}

void Discovery::Advertise(const SessionAd& ad) {
  std::lock_guard<std::mutex> lock(mutex_);
  advertised_ = ad;
  advertised_->instance = options_.instance;
  Send(EncodeAnnounce(options_.title_id, *advertised_), std::nullopt);
  next_announce_ = std::chrono::steady_clock::now() + options_.announce_interval;
}

void Discovery::Unadvertise(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!advertised_ || advertised_->session_id != id) return;
  advertised_.reset();
  Send(EncodeLeave(options_.title_id, options_.instance, id), std::nullopt);
}

bool Discovery::advertising() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return advertised_.has_value();
}

std::vector<RemoteSession> Discovery::Search(std::chrono::milliseconds wait, size_t enough) {
  std::unique_lock<std::mutex> lock(mutex_);
  Send(EncodeQuery(options_.title_id, options_.instance), std::nullopt);
  std::vector<RemoteSession> result;
  changed_.wait_for(lock, wait, [&] {
    result.clear();
    std::copy_if(sessions_.begin(), sessions_.end(), std::back_inserter(result), SameRules);
    return !running_ || result.size() >= enough;
  });
  std::sort(result.begin(), result.end(),
            [](const auto& a, const auto& b) { return a.last_seen > b.last_seen; });
  return result;
}

std::vector<RemoteSession> Discovery::Snapshot() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<RemoteSession> result;
  std::copy_if(sessions_.begin(), sessions_.end(), std::back_inserter(result), SameRules);
  return result;
}

std::vector<RemoteSession> Discovery::OtherVersions() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<RemoteSession> result;
  std::remove_copy_if(sessions_.begin(), sessions_.end(), std::back_inserter(result), SameRules);
  return result;
}

std::optional<RemoteSession> Discovery::Find(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& s : sessions_)
    if (s.ad.session_id == id && SameRules(s)) return s;
  return std::nullopt;
}

std::optional<RemoteSession> Discovery::FindByAddress(uint32_t source) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& s : sessions_)
    if (s.source == source && SameRules(s)) return s;
  return std::nullopt;
}

void Discovery::SetLocalXnAddr(const XnAddr& xnaddr) {
  std::lock_guard<std::mutex> lock(mutex_);
  local_xnaddr_ = xnaddr;
}

bool Discovery::Ours(uint32_t ip) const {
  return IsPrivateAddress(ip) ||
         std::any_of(interfaces_.begin(), interfaces_.end(),
                     [&](const auto& i) { return i.mask && !((ip ^ i.address) & i.mask); });
}

void Discovery::Look(uint32_t address, uint16_t port) {
  std::lock_guard<std::mutex> lock(mutex_);
  look_ = std::make_pair(address, port ? port : options_.port);
  Send(EncodeQuery(options_.title_id, options_.instance), look_);
  next_look_ = std::chrono::steady_clock::now() + options_.announce_interval;
}

void Discovery::LookNoFurther() {
  std::lock_guard<std::mutex> lock(mutex_);
  look_.reset();
}

std::optional<uint32_t> Discovery::looking() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return look_ ? std::optional(look_->first) : std::nullopt;
}

Discovery::Question* Discovery::Asked(uint32_t ip) {
  for (auto& q : questions_)
    if (q.ip == ip) return &q;
  return nullptr;
}

void Discovery::SendJoin(Question& q) {
  Message m;
  m.instance = options_.instance;
  m.nonce = q.nonce;
  m.token = q.token;
  m.code = q.code;
  if (local_xnaddr_) m.xnaddr = *local_xnaddr_;
  Send(EncodeJoin(options_.title_id, m), std::make_pair(q.ip, q.port));
  q.next = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
}

void Discovery::Ask(uint32_t address, const std::string& code, uint16_t port) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::erase_if(questions_, [&](const auto& q) { return q.ip == address; });
  if (questions_.size() >= kMaxPeers) questions_.erase(questions_.begin());
  Question q;
  q.ip = address;
  q.port = port ? port : options_.port;
  q.code = code;
  q.nonce = RandomU64();
  q.until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  questions_.push_back(std::move(q));
  SendJoin(questions_.back());
}

std::optional<Answer> Discovery::WaitAnswer(uint32_t address, std::chrono::milliseconds wait) {
  std::unique_lock<std::mutex> lock(mutex_);
  changed_.wait_for(lock, wait, [&] {
    const auto* q = Asked(address);
    return !running_ || !q || q->done;
  });
  const auto* q = Asked(address);
  return q ? q->answer : std::nullopt;
}

std::optional<uint32_t> Discovery::SeenAs(uint32_t address) const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& q : questions_)
    if (q.ip == address && q.seen) return q.seen;
  return std::nullopt;
}

DiscoveryStats Discovery::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

void Discovery::SetChangeCallback(std::function<void()> callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  on_change_ = std::move(callback);
}

void Discovery::Run() {
  std::vector<uint8_t> buffer(kMaxDatagram + 1);
  while (running_) {
    const int ready = WaitReadable(Native(socket_), 100);
    if (ready > 0) {
      sockaddr_in from{};
      socklen_t from_len = sizeof(from);
      const int got = recvfrom(Native(socket_), reinterpret_cast<char*>(buffer.data()),
                               int(buffer.size()), 0, reinterpret_cast<sockaddr*>(&from),
                               &from_len);
      // got > kMaxDatagram means the datagram was larger than the protocol allows
      // (Linux truncates it). Windows reports such a datagram as WSAEMSGSIZE instead.
      if (got >= 0) {
        Handle(buffer.data(), size_t(got), ntohl(from.sin_addr.s_addr), ntohs(from.sin_port));
      }
#if defined(_WIN32)
      else if (WSAGetLastError() == WSAEMSGSIZE) {
        std::lock_guard<std::mutex> lock(mutex_);
        ++stats_.received;
        ++stats_.rejected_malformed;
      }
#endif
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    if (advertised_ && now >= next_announce_) {
      Send(EncodeAnnounce(options_.title_id, *advertised_), std::nullopt);
      next_announce_ = now + options_.announce_interval;
    }
    if (look_ && now >= next_look_) {
      Send(EncodeQuery(options_.title_id, options_.instance), look_);
      next_look_ = now + options_.announce_interval;
    }
    for (auto& q : questions_)
      if (!q.done && now >= q.until) q.done = true, changed_.notify_all();
      else if (!q.done && now >= q.next) SendJoin(q);
    Expire();
  }
}

void Discovery::Handle(const uint8_t* data, size_t size, uint32_t source, uint16_t source_port) {
  std::function<void()> notify;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    ++stats_.received;
    auto message = Decode(data, size, options_.title_id);
    if (!message) {
      ++stats_.rejected_malformed;
      return;
    }
    if (message->instance == options_.instance) return;  // our own broadcast
    ++stats_.accepted;
    const auto now = std::chrono::steady_clock::now();
    switch (message->type) {
      case MessageType::kQuery:
        // A QUERY is as large as the largest ANNOUNCE, so nobody gets more than
        // was sent in their name. Each sender still gets one answer in 250 ms.
        if (!advertised_ || !ReplyAllowed(source, now)) return;
        Send(EncodeAnnounce(options_.title_id, *advertised_), std::make_pair(source, source_port));
        return;
      case MessageType::kAnnounce: {
        // Of the matches out on the internet, only the one the player asked for.
        const bool asked = look_ && look_->first == source;
        if (!asked && !Ours(source)) {
          ++stats_.rejected_source;
          return;
        }
        // Players connect to the address the announce came from, never to one
        // written inside it, so a packet cannot send them anywhere else.
        PinToSender(message->ad.host_xnaddr, source);
        auto it = std::find_if(sessions_.begin(), sessions_.end(), [&](const auto& s) {
          return s.ad.session_id == message->ad.session_id;
        });
        if (it == sessions_.end()) {
          // Full, or this sender already lists enough: ignore new sessions.
          const auto from_sender = std::count_if(sessions_.begin(), sessions_.end(),
                                                 [&](const auto& s) { return s.source == source; });
          if (size_t(from_sender) >= kMaxSessionsPerSender) break;
          if (sessions_.size() >= kMaxSessions) {
            if (!asked) break;
            sessions_.erase(sessions_.begin());  // a full list does not hide the one asked for
          }
          sessions_.push_back({std::move(message->ad), source, now});
        } else if (it->source == source && it->ad.instance == message->ad.instance) {
          // Only its own host updates it. The ids travel in every announce, so they
          // prove nothing without the address. A host that is heard from two addresses
          // stays at the first; one that moved is listed again once this entry expires.
          it->ad = std::move(message->ad);
          it->last_seen = now;
        }
        break;
      }
      case MessageType::kJoin: {
        if (message->rules != kLanRules) return;  // plays by other rules: no player of ours
        PinToSender(message->xnaddr, source);
        Message reply;
        reply.instance = options_.instance;
        reply.nonce = message->nonce;
        reply.token = message->token;
        reply.answer = gate_.Ask(source, source_port, &reply.token, message->code, message->xnaddr, now);
        if (reply.answer == Answer::kWelcome) {
          reply.seen = source;
          if (local_xnaddr_) reply.xnaddr = *local_xnaddr_;
        }
        Send(EncodeAnswer(options_.title_id, reply), std::make_pair(source, source_port));
        break;
      }
      case MessageType::kAnswer: {
        Question* q = Asked(source);
        if (message->rules != kLanRules || !q || q->done || q->nonce != message->nonce) return;
        if (message->answer == Answer::kToken) {
          q->token = message->token;
          if (++q->tokens <= 3) SendJoin(*q);  // more than one is rare: it was too old
          return;
        }
        q->answer = message->answer;
        if (message->answer == Answer::kWelcome) {
          PinToSender(message->xnaddr, source);
          gate_.LetIn(source, message->xnaddr, now);
          q->seen = message->seen;
        }
        // Without a match there now, it may have one in a moment.
        q->done = message->answer != Answer::kClosed;
        break;
      }
      case MessageType::kLeave:
        sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                       [&](const auto& s) {
                                         return s.source == source &&
                                                s.ad.session_id == message->session_id &&
                                                s.ad.instance == message->instance;
                                       }),
                        sessions_.end());
        break;
    }
    notify = on_change_;
  }
  changed_.notify_all();
  if (notify) notify();
}

bool Discovery::ReplyAllowed(uint32_t source, std::chrono::steady_clock::time_point now) {
  for (auto& [ip, last] : replies_) {
    if (ip != source) continue;
    if (now - last < std::chrono::milliseconds(250)) return false;
    last = now;
    return true;
  }
  if (replies_.size() >= kMaxPeers) replies_.erase(replies_.begin());
  replies_.emplace_back(source, now);
  return true;
}

void Discovery::Expire() {
  const auto now = std::chrono::steady_clock::now();
  const auto before = sessions_.size();
  sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                 [&](const auto& s) { return now - s.last_seen > options_.expiry; }),
                  sessions_.end());
  if (sessions_.size() != before) changed_.notify_all();
}

}  // namespace ht::lan
