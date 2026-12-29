// SPDX-License-Identifier: GPL-3.0-only
#include "https_client.h"
#include "tls_stream.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace recomp::update {
namespace {

using Status = TlsStream::Status;

constexpr int kMostRedirects = 5;
constexpr size_t kLongestHeader = 64u << 10;
constexpr size_t kBufferSize = 256u << 10;

struct Address {
  std::string host;
  std::string port = "443";
  std::string path = "/";
};

std::optional<Address> ParseAddress(std::string_view text) {
  constexpr std::string_view kScheme = "https://";
  const bool printable = std::all_of(text.begin(), text.end(), [](char c) {
    return static_cast<unsigned char>(c) > ' ' && static_cast<unsigned char>(c) < 0x7F;
  });
  if (!text.starts_with(kScheme) || !printable)
    return std::nullopt;
  text.remove_prefix(kScheme.size());
  Address address;
  const size_t slash = text.find('/');
  if (slash != std::string_view::npos)
    address.path = text.substr(slash);
  const std::string_view authority = text.substr(0, slash);
  const size_t colon = authority.find(':');
  address.host = authority.substr(0, colon);
  if (colon != std::string_view::npos)
    address.port = authority.substr(colon + 1);
  if (address.host.empty() || address.host.find('@') != std::string::npos || address.port.empty())
    return std::nullopt;
  return address;
}

std::optional<uint64_t> ParseNumber(std::string_view text, int base = 10) {
  uint64_t number = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number, base);
  if (error != std::errc() || end != text.data() + text.size())
    return std::nullopt;
  return number;
}

struct Header {
  int status = 0;
  std::map<std::string, std::string> fields;

  std::string Field(const char* name) const {
    const auto found = fields.find(name);
    return found == fields.end() ? std::string() : found->second;
  }
};

std::optional<Header> ParseHeader(std::string_view text) {
  constexpr size_t kStatusAt = 9, kStatusLength = 3;
  if (!text.starts_with("HTTP/1.") || text.size() < kStatusAt + kStatusLength)
    return std::nullopt;
  const auto status = ParseNumber(text.substr(kStatusAt, kStatusLength));
  if (!status)
    return std::nullopt;
  Header header{int(*status), {}};
  while (true) {
    const size_t end = text.find("\r\n");
    if (end == std::string_view::npos)
      return header;
    text.remove_prefix(end + 2);
    const std::string_view line = text.substr(0, text.find("\r\n"));
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos)
      continue;
    std::string name(line.substr(0, colon));
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    std::string_view value = line.substr(colon + 1);
    value.remove_prefix(std::min(value.find_first_not_of(" \t"), value.size()));
    header.fields[name] = value;
  }
}

class Exchange {
 public:
  explicit Exchange(const Transfer& transfer)
      : transfer_(transfer), stream_(transfer.stopped), buffer_(kBufferSize) {}

  Status Request(const Address& address, bool keep_open = false);
  const Header& header() const { return header_; }
  Outcome ReceiveBody();

 private:
  Status Fill();
  Status ReadLine(std::string* line);
  Outcome Deliver(uint64_t size);
  Outcome ReceiveChunks();
  Outcome ReceiveUntilClosed();

  const Transfer& transfer_;
  TlsStream stream_;
  Header header_;
  std::vector<uint8_t> buffer_;
  size_t begin_ = 0;
  size_t end_ = 0;
  bool connected_ = false;
};

Outcome ToOutcome(Status status) {
  if (status == Status::kStopped)
    return Outcome::kStopped;
  return status == Status::kNotTrusted ? Outcome::kNotTrusted : Outcome::kInterrupted;
}

Status Exchange::Fill() {
  begin_ = 0;
  end_ = 0;
  return stream_.Read(buffer_.data(), buffer_.size(), &end_);
}

Status Exchange::ReadLine(std::string* line) {
  line->clear();
  while (line->size() < kLongestHeader) {
    if (begin_ == end_) {
      if (const Status status = Fill(); status != Status::kOk)
        return status;
    }
    const char next = char(buffer_[begin_++]);
    if (next == '\n') {
      if (!line->empty() && line->back() == '\r')
        line->pop_back();
      return Status::kOk;
    }
    *line += next;
  }
  return Status::kFailed;
}

Status Exchange::Request(const Address& address, bool keep_open) {
  Status status = Status::kOk;
  if (!connected_) {
    status = stream_.Connect(address.host, address.port);
    if (status != Status::kOk)
      return status;
    connected_ = true;
  }
  std::string request = "GET " + address.path + " HTTP/1.1\r\nHost: " + address.host +
                        "\r\nUser-Agent: recomp-installer\r\nAccept: */*\r\n"
                        "Accept-Encoding: identity\r\nConnection: " +
                        (keep_open ? "keep-alive" : "close") + "\r\n";
  if (transfer_.first_byte || transfer_.end_byte) {
    request += "Range: bytes=" + std::to_string(transfer_.first_byte) + "-";
    if (transfer_.end_byte)
      request += std::to_string(transfer_.end_byte - 1);
    request += "\r\n";
  }
  status = stream_.Write(request + "\r\n");
  std::string text;
  for (std::string line; status == Status::kOk;) {
    status = ReadLine(&line);
    if (line.empty() || text.size() > kLongestHeader)
      break;
    text += line + "\r\n";
  }
  if (status != Status::kOk)
    return status;
  const auto header = ParseHeader(text);
  if (!header)
    return Status::kFailed;
  header_ = *header;
  return Status::kOk;
}

Outcome Exchange::Deliver(uint64_t size) {
  while (size > 0) {
    if (begin_ == end_) {
      if (const Status status = Fill(); status != Status::kOk)
        return ToOutcome(status);
    }
    const size_t count = size_t(std::min<uint64_t>(size, end_ - begin_));
    if (!transfer_.receive(&buffer_[begin_], count))
      return Outcome::kStopped;
    begin_ += count;
    size -= count;
  }
  return Outcome::kComplete;
}

Outcome Exchange::ReceiveChunks() {
  std::string line;
  while (true) {
    if (const Status status = ReadLine(&line); status != Status::kOk)
      return ToOutcome(status);
    const auto size = ParseNumber(std::string_view(line).substr(0, line.find_first_of("; ")), 16);
    if (!size)
      return Outcome::kInterrupted;
    if (*size == 0)
      return Outcome::kComplete;
    if (const Outcome outcome = Deliver(*size); outcome != Outcome::kComplete)
      return outcome;
    if (const Status status = ReadLine(&line); status != Status::kOk || !line.empty())
      return ToOutcome(status);
  }
}

Outcome Exchange::ReceiveUntilClosed() {
  while (true) {
    if (const Outcome outcome = Deliver(end_ - begin_); outcome != Outcome::kComplete)
      return outcome;
    if (const Status status = Fill(); status != Status::kOk)
      return status == Status::kClosed ? Outcome::kComplete : ToOutcome(status);
  }
}

Outcome Exchange::ReceiveBody() {
  if (header_.Field("transfer-encoding") == "chunked")
    return ReceiveChunks();
  const std::string length = header_.Field("content-length");
  if (length.empty())
    return ReceiveUntilClosed();
  const auto size = ParseNumber(length);
  return size ? Deliver(*size) : Outcome::kInterrupted;
}

std::optional<Response> Accepted(const Header& header, uint64_t first_byte) {
  constexpr int kWhole = 200, kPart = 206;
  if (header.status == kWhole)
    return Response{header.status, 0};
  const std::string range = "bytes " + std::to_string(first_byte) + "-";
  if (header.status == kPart && header.Field("content-range").starts_with(range))
    return Response{header.status, first_byte};
  return std::nullopt;
}

}  // namespace

Outcome Fetch(const Transfer& transfer) {
  std::string next = transfer.address;
  for (int i = 0; i <= kMostRedirects; ++i) {
    const auto address = ParseAddress(next);
    if (!address)
      return Outcome::kRefused;
    Exchange exchange(transfer);
    if (const Status status = exchange.Request(*address); status != Status::kOk)
      return ToOutcome(status);
    const Header& header = exchange.header();
    if (header.status >= 300 && header.status < 400) {
      next = header.Field("location");
      if (next.starts_with('/'))
        next = "https://" + address->host + ":" + address->port + next;
      continue;
    }
    if (header.status >= 500)
      return Outcome::kInterrupted;
    const auto response = Accepted(header, transfer.first_byte);
    if (!response)
      return Outcome::kRefused;
    if (!transfer.begin(*response))
      return Outcome::kStopped;
    return exchange.ReceiveBody();
  }
  return Outcome::kRefused;
}

struct RangeReader::State {
  std::string origin;
  std::string direct;  // Where the redirects led. Asked first, as long as it works.
  std::optional<Address> address;
  std::unique_ptr<Exchange> exchange;
  Transfer transfer;

  Outcome Open(std::string next);
  Outcome Receive();
};

Outcome RangeReader::State::Open(std::string next) {
  for (int i = 0; i <= kMostRedirects; ++i) {
    address = ParseAddress(next);
    if (!address)
      return Outcome::kRefused;
    exchange = std::make_unique<Exchange>(transfer);
    if (const Status status = exchange->Request(*address, true); status != Status::kOk)
      return ToOutcome(status);
    const Header& header = exchange->header();
    if (header.status >= 300 && header.status < 400) {
      next = header.Field("location");
      if (next.starts_with('/'))
        next = "https://" + address->host + ":" + address->port + next;
      continue;
    }
    if (header.status >= 500 || header.status == 429)
      return Outcome::kInterrupted;
    direct = next;
    return Outcome::kComplete;
  }
  return Outcome::kRefused;
}

Outcome RangeReader::State::Receive() {
  constexpr int kPart = 206;
  const Header& header = exchange->header();
  const auto response = Accepted(header, transfer.first_byte);
  const auto length = ParseNumber(header.Field("content-length"));
  if (!response || response->status != kPart || length != transfer.end_byte - transfer.first_byte)
    return Outcome::kRefused;
  const bool closes = header.Field("connection") == "close";
  const Outcome outcome = exchange->ReceiveBody();
  if (outcome != Outcome::kComplete || closes)
    exchange.reset();
  return outcome;
}

RangeReader::RangeReader(std::string address, std::function<bool()> stopped)
    : state_(std::make_unique<State>()) {
  state_->origin = std::move(address);
  state_->transfer.stopped = std::move(stopped);
}

RangeReader::~RangeReader() = default;

Outcome RangeReader::Read(uint64_t first_byte, uint64_t end_byte,
                          const std::function<bool(const uint8_t* data, size_t size)>& receive) {
  State& state = *state_;
  state.transfer.first_byte = first_byte;
  state.transfer.end_byte = end_byte;
  state.transfer.receive = receive;
  if (state.exchange) {
    // The server may have closed a connection that waited.
    constexpr int kPart = 206;
    if (state.exchange->Request(*state.address, true) == Status::kOk &&
        state.exchange->header().status == kPart) {
      return state.Receive();
    }
    state.exchange.reset();
    if (state.transfer.stopped())
      return Outcome::kStopped;
  }
  Outcome opened = Outcome::kRefused;
  if (!state.direct.empty())
    opened = state.Open(std::exchange(state.direct, {}));
  if (opened == Outcome::kRefused || (opened == Outcome::kComplete && state.exchange->header().status >= 400))
    opened = state.Open(state.origin);
  if (opened != Outcome::kComplete) {
    state.exchange.reset();
    return opened;
  }
  const Outcome outcome = state.Receive();
  if (outcome != Outcome::kComplete)
    state.exchange.reset();
  return outcome;
}

}  // namespace recomp::update
