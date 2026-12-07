// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// util.h - settings file (a small TOML subset) and firmware loading (ELF32 or raw binary).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace vp_demo {

// Settings: "section.key" -> value. Supports [section], key = "string" | integer (dec/0x) | true/false, # comments.
class Settings {
 public:
  std::map<std::string, std::string> kv;

  void load_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open settings file " + path);
    std::string line, section;
    int n = 0;
    while (std::getline(f, line)) {
      n++;
      line = strip_comment(line);
      line = trim(line);
      if (line.empty()) continue;
      if (line.front() == '[') {
        if (line.back() != ']') throw std::runtime_error(path + ":" + std::to_string(n) + ": bad section");
        section = trim(line.substr(1, line.size() - 2));
        continue;
      }
      auto eq = line.find('=');
      if (eq == std::string::npos) throw std::runtime_error(path + ":" + std::to_string(n) + ": expected key = value");
      std::string k = trim(line.substr(0, eq)), v = unquote(trim(line.substr(eq + 1)));
      kv[section.empty() ? k : section + "." + k] = v;
    }
  }
  void set(const std::string& assignment) {  // "section.key=value" from the command line
    auto eq = assignment.find('=');
    if (eq == std::string::npos) throw std::runtime_error("--set expects section.key=value, got " + assignment);
    kv[trim(assignment.substr(0, eq))] = unquote(trim(assignment.substr(eq + 1)));
  }
  std::string str(const std::string& k, const std::string& def = "") const {
    auto it = kv.find(k);
    return it == kv.end() ? def : it->second;
  }
  long long num(const std::string& k, long long def) const {
    auto it = kv.find(k);
    return it == kv.end() ? def : std::stoll(it->second, nullptr, 0);
  }
  bool flag(const std::string& k, bool def) const {
    auto it = kv.find(k);
    if (it == kv.end()) return def;
    return it->second == "true" || it->second == "1" || it->second == "yes";
  }

 private:
  static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }
  static std::string strip_comment(const std::string& s) {
    bool q = false;
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] == '"') q = !q;
      if (s[i] == '#' && !q) return s.substr(0, i);
    }
    return s;
  }
  static std::string unquote(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') return s.substr(1, s.size() - 2);
    return s;
  }
};

// Firmware image as IMEM words. Accepts an ELF32 RISC-V executable (PT_LOAD segments inside IMEM) or a
// raw .bin. Rejects images that do not fit, so a program that loads here also fits the silicon.
inline std::vector<uint32_t> load_firmware(const std::string& path, uint32_t imem_bytes) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open firmware " + path);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::vector<uint8_t> img;
  auto rd16 = [&](size_t o) { return uint32_t(d.at(o)) | uint32_t(d.at(o + 1)) << 8; };
  auto rd32 = [&](size_t o) { return rd16(o) | rd16(o + 2) << 16; };
  if (d.size() >= 52 && std::memcmp(d.data(), "\x7f" "ELF", 4) == 0) {
    if (d[4] != 1 || d[5] != 1) throw std::runtime_error(path + ": not a 32-bit little-endian ELF");
    if (rd16(18) != 243) throw std::runtime_error(path + ": not a RISC-V ELF");
    uint32_t phoff = rd32(28), phentsize = rd16(42), phnum = rd16(44);
    for (uint32_t i = 0; i < phnum; i++) {
      size_t p = phoff + i * phentsize;
      if (rd32(p) != 1) continue;  // PT_LOAD
      uint32_t off = rd32(p + 4), paddr = rd32(p + 12), filesz = rd32(p + 16);
      if (filesz == 0) continue;
      if (paddr >= 0x10000000u) throw std::runtime_error(path + ": initialised data in DMEM is not allowed (.data/.rodata)");
      if (paddr + filesz > imem_bytes)
        throw std::runtime_error(path + ": program is " + std::to_string(paddr + filesz) + " bytes, IMEM is " +
                                 std::to_string(imem_bytes));
      if (img.size() < paddr + filesz) img.resize(paddr + filesz, 0);
      std::memcpy(img.data() + paddr, d.data() + off, filesz);
    }
  } else {
    img = d;
    if (img.size() > imem_bytes) throw std::runtime_error(path + ": binary larger than IMEM");
  }
  img.resize((img.size() + 3) & ~size_t(3), 0);
  std::vector<uint32_t> w(img.size() / 4);
  std::memcpy(w.data(), img.data(), img.size());
  return w;
}

}  // namespace vp_demo
