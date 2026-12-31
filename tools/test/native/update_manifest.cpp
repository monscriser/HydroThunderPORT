#include "ht_update_manifest.h"
#include <cassert>
#include <iostream>
#include <sstream>

// Reads cases made by update_manifest.py: "<sig|manifest> <0|1> <key> <signature> <message>", all in hexadecimal.
using namespace ht::update;
static std::string Bytes(const std::string& hex) {
  std::string out;
  if (hex == "-") return out;
  for (size_t i = 0; i < hex.size(); i += 2) out += char(std::stoi(hex.substr(i, 2), nullptr, 16));
  return out;
}
int main() {
  std::string line;
  int count = 0, wrong = 0;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string kind, key_hex, signature, message;
    bool expected;
    in >> kind >> expected >> key_hex >> signature >> message;
    Digest key;
    const auto raw = Bytes(key_hex);
    std::copy_n(raw.begin(), key.size(), key.begin());
    bool result;
    if (kind == "sig") {
      ed25519::Hash s;
      const auto b = Bytes(signature);
      std::copy_n(b.begin(), s.size(), s.begin());
      result = ed25519::Verify(key, s, Bytes(message));
    } else {
      const auto manifest = Manifest::Open(Bytes(message), signature, key);
      result = manifest.has_value();
      if (result) {
        const auto item = manifest->For("windows-x64");
        result = item && item->tag == "2.1.0" && item->bytes == 3 && !manifest->For("other");
      }
    }
    ++count;
    if (result != expected) ++wrong, std::cout << "WRONG " << line.substr(0, 200) << "\n";
  }
  std::cout << count << " cases, " << wrong << " wrong\n";
  return count && !wrong ? 0 : 1;
}
