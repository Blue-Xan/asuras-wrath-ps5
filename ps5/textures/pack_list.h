// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace recomp::textures {

inline bool Hex(std::string_view s, size_t n) {
  return s.size() == n && s.find_first_not_of("0123456789abcdef") == s.npos;
}

inline bool Scope(std::string_view s) {
  return s == "base" || (s.size() == 42 && s.find_first_not_of("0123456789ABCDEF") == s.npos);
}

inline bool FilmName(std::string_view s) {
  constexpr auto stem = "abcdefghijklmnopqrstuvwxyz0123456789";
  if (s.size() < 5 || s.size() > 124 || !s.ends_with(".avc") || s.find_first_of(stem) != 0)
    return false;
  s.remove_suffix(4);
  return s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == s.npos;
}

inline bool FileName(std::string_view s) {
  if (s.starts_with("films/"))
    return FilmName(s.substr(6));
  if (s.starts_with("interface/"))
    s.remove_prefix(10);
  return s == "index.txt" || (s.size() == 20 && Hex(s.substr(0, 16), 16) && s.ends_with(".tex"));
}

struct Entry {
  std::string name, digest;
  uint64_t offset = 0, bytes = 0, stored = 0;
  bool zstd = false;
};

struct Piece {
  uint64_t bytes = 0;
  std::string digest;
};

struct Part {
  std::string digest;
  uint64_t bytes = 0;
  std::vector<Entry> entries;
  std::vector<Piece> pieces;  // A film is assembled from one or more raw parts.
};

struct List {
  std::string version;
  int parallel = 1;
  std::vector<Part> parts;
  std::array<std::string, 2> index;
};

// The file order defines offsets. Only validated basenames come from the server.
inline bool ParseList(const std::string& text, const std::set<std::string>& wanted, List& list) {
  if (text.empty() || text.size() > (16u << 20) || text.back() != '\n')
    return false;
  std::istringstream lines(text);
  std::string line, tag, extra;
  if (!std::getline(lines, line))
    return false;
  std::istringstream header(line);
  int format = 0;
  if (!(header >> tag >> format >> list.version >> list.parallel) || tag != "bluexan" ||
      (format < 1 || format > 3) || list.version.size() > 48 ||
      (list.parallel != 1 && list.parallel != 2) ||
      list.version.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-_")
          != std::string::npos || header >> extra)
    return false;
  std::map<std::string, std::string> direct, films;
  std::map<std::string, std::pair<int, std::string>> aliases;
  std::set<std::string> conflicts, found;
  std::string scope, key;
  int role = 0;
  uint64_t offset = 0, length = 0;
  bool selected = false, film = false;
  size_t count = 0;
  while (std::getline(lines, line)) {
    if (line.size() > 256 || ++count > 250000)
      return false;
    std::istringstream row(line);
    if (!(row >> tag))
      return false;
    if (tag == "film" && format >= 2) {
      Part part;
      std::string name;
      if (offset != length || !(row >> scope >> name >> part.bytes >> part.digest) ||
          !Scope(scope) || !FilmName(name) || !part.bytes || part.bytes >= 2000000000ull ||
          !Hex(part.digest, 64) || row >> extra)
        return false;
      key.clear();
      film = true;
      length = part.bytes;
      offset = 0;
      selected = wanted.contains(scope);
      if (selected) {
        found.insert(scope);
        const auto value = part.digest + std::to_string(length);
        const auto [it, inserted] = films.emplace(name, value);
        if (!inserted && it->second != value)
          return false;
        selected = inserted;
        if (selected) {
          part.entries.push_back({"films/" + name, part.digest, 0, length, length});
          list.parts.push_back(std::move(part));
        }
      }
    } else if (tag == "piece" && film) {
      Piece piece;
      if (!(row >> piece.bytes >> piece.digest) || !piece.bytes || piece.bytes > (1u << 30) ||
          piece.bytes > length - offset || !Hex(piece.digest, 64) || row >> extra)
        return false;
      offset += piece.bytes;
      if (selected)
        list.parts.back().pieces.push_back(std::move(piece));
    } else if (tag == "part") {
      Part part;
      if (offset != length || !(row >> scope >> part.bytes >> part.digest) || !Scope(scope) ||
          !part.bytes || part.bytes > (1u << 30) || !Hex(part.digest, 64) || row >> extra)
        return false;
      length = part.bytes;
      offset = 0;
      film = false;
      key.clear();
      selected = wanted.contains(scope);
      if (selected) {
        found.insert(scope);
        list.parts.push_back(std::move(part));
      }
    } else if (!film && (tag == "file" || (tag == "ztex" && format == 3))) {
      std::string kind;
      Entry e;
      e.zstd = tag == "ztex";
      e.offset = offset;
      if (!(row >> kind >> key >> e.bytes >> e.stored >> e.digest) || !Hex(key, 16) ||
          !Hex(e.digest, 64) || (kind != "game" && kind != "interface") || e.bytes < 64 ||
          e.bytes > (352u << 20) || !e.stored || e.stored > e.bytes || e.stored > length - offset ||
          (e.zstd && (e.bytes % 16 || e.stored <= 52 || e.stored >= e.bytes)) || row >> extra)
        return false;
      offset += e.stored;
      role = kind == "interface";
      if (selected) {
        e.name = (role ? "interface/" : "") + key + ".tex";
        const auto [it, inserted] = direct.emplace(key, kind + e.digest);
        if (inserted)
          list.parts.back().entries.push_back(std::move(e));
        else if (it->second != kind + e.digest)
          return false;
      }
    } else if (tag == "alias") {
      std::string small;
      unsigned w, h;
      if (key.empty() || !(row >> small >> w >> h) || !Hex(small, 16) || !w || w > 8192 ||
          !h || h > 8192 || row >> extra)
        return false;
      if (selected) {
        const auto value = std::pair{role, small + " " + std::to_string(w) + " " +
                                           std::to_string(h) + " " + key + "\n"};
        const auto [it, inserted] = aliases.emplace(small, value);
        if (!inserted && it->second != value)
          conflicts.insert(small);
      }
    } else {
      return false;
    }
  }
  if (offset != length || direct.empty() || !found.contains("base") || found != wanted)
    return false;
  for (const auto& [small, alias] : aliases)
    if (!direct.contains(small) && !conflicts.contains(small))
      list.index[alias.first] += alias.second;
  return true;
}

}  // namespace recomp::textures
