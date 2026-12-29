// SPDX-License-Identifier: GPL-3.0-only
#include "certificates.h"
#include "tls_stream.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <utility>

#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

extern "C" int mbedtls_hardware_poll(void*, unsigned char* output, size_t size, size_t* written) {
  arc4random_buf(output, size);
  *written = size;
  return 0;
}

namespace recomp::update {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kLongestSilence = std::chrono::seconds(20);
constexpr int kPollMilliseconds = 200;

int SendToSocket(void* context, const unsigned char* data, size_t size) {
#ifdef MSG_NOSIGNAL
  constexpr int kFlags = MSG_NOSIGNAL;
#else
  constexpr int kFlags = 0;
#endif
  const ssize_t count = send(*static_cast<int*>(context), data, size, kFlags);
  if (count >= 0)
    return int(count);
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE
                                                                   : MBEDTLS_ERR_SSL_CONN_EOF;
}

int ReceiveFromSocket(void* context, unsigned char* data, size_t size) {
  const ssize_t count = recv(*static_cast<int*>(context), data, size, 0);
  if (count >= 0)
    return int(count);
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ
                                                                   : MBEDTLS_ERR_SSL_CONN_EOF;
}

}  // namespace

struct TlsStream::Session {
  Session() {
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
    mbedtls_x509_crt_init(&authorities);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&random);
  }
  ~Session() {
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
    mbedtls_x509_crt_free(&authorities);
    mbedtls_ctr_drbg_free(&random);
    mbedtls_entropy_free(&entropy);
  }

  bool Prepare(const std::string& host, int* socket) {
    if (psa_crypto_init() != PSA_SUCCESS ||
        mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, nullptr, 0) != 0 ||
        mbedtls_x509_crt_parse(&authorities, Certificates(), CertificatesSize()) < 0 ||
        mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
      return false;
    }
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config, &authorities, nullptr);
    mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &random);
    if (mbedtls_ssl_setup(&ssl, &config) != 0 || mbedtls_ssl_set_hostname(&ssl, host.c_str()) != 0)
      return false;
    mbedtls_ssl_set_bio(&ssl, socket, SendToSocket, ReceiveFromSocket, nullptr);
    return true;
  }

  mbedtls_ssl_context ssl;
  mbedtls_ssl_config config;
  mbedtls_x509_crt authorities;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context random;
};

TlsStream::TlsStream(std::function<bool()> stopped) : stopped_(std::move(stopped)) {}

TlsStream::~TlsStream() {
  if (socket_ >= 0)
    close(socket_);
}

TlsStream::Status TlsStream::WaitFor(short events) {
  const auto deadline = Clock::now() + kLongestSilence;
  while (Clock::now() < deadline) {
    if (stopped_())
      return Status::kStopped;
    pollfd waiting{socket_, events, 0};
    const int ready = poll(&waiting, 1, kPollMilliseconds);
    if (ready > 0)
      return Status::kOk;
    if (ready < 0 && errno != EINTR)
      return Status::kFailed;
  }
  return Status::kFailed;
}

TlsStream::Status TlsStream::OpenSocket(const std::string& host, const std::string& port) {
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* found = nullptr;
  if (getaddrinfo(host.c_str(), port.c_str(), &hints, &found) != 0)
    return Status::kFailed;
  const std::unique_ptr<addrinfo, void (*)(addrinfo*)> addresses(found, freeaddrinfo);
  for (const addrinfo* address = found; address; address = address->ai_next) {
    if (stopped_())
      return Status::kStopped;
    if (socket_ >= 0)
      close(socket_);
    socket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_ < 0 || fcntl(socket_, F_SETFL, fcntl(socket_, F_GETFL, 0) | O_NONBLOCK) != 0)
      return Status::kFailed;
#ifdef __FreeBSD__
    // A download of many gigabytes needs a window that fills a fast line. The
    // system refuses a size above its limit, so ask again for less.
    for (int size = 4 << 20; size >= 256 << 10; size /= 2) {
      if (setsockopt(socket_, SOL_SOCKET, SO_RCVBUF, &size, sizeof size) == 0)
        break;
    }
#endif
#ifdef SO_NOSIGPIPE
    const int on = 1;
    setsockopt(socket_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    if (connect(socket_, address->ai_addr, address->ai_addrlen) == 0)
      return Status::kOk;
    if (errno != EINPROGRESS)
      continue;
    const Status waited = WaitFor(POLLOUT);
    if (waited == Status::kStopped)
      return waited;
    int problem = 0;
    socklen_t size = sizeof problem;
    if (waited == Status::kOk && getsockopt(socket_, SOL_SOCKET, SO_ERROR, &problem, &size) == 0 &&
        problem == 0) {
      return Status::kOk;
    }
  }
  return Status::kFailed;
}

template <typename Operation>
TlsStream::Status TlsStream::Repeat(const Operation& operation, int* result) {
  while (true) {
    if (stopped_())
      return Status::kStopped;
    *result = operation();
    if (*result == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
      continue;
    if (*result != MBEDTLS_ERR_SSL_WANT_READ && *result != MBEDTLS_ERR_SSL_WANT_WRITE)
      return *result < 0 ? Status::kFailed : Status::kOk;
    const Status waited = WaitFor(*result == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT);
    if (waited != Status::kOk)
      return waited;
  }
}

TlsStream::Status TlsStream::Connect(const std::string& host, const std::string& port) {
  if (const Status opened = OpenSocket(host, port); opened != Status::kOk)
    return opened;
  session_ = std::make_unique<Session>();
  if (!session_->Prepare(host, &socket_))
    return Status::kFailed;
  int result = 0;
  const Status status = Repeat([this] { return mbedtls_ssl_handshake(&session_->ssl); }, &result);
  return result == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ? Status::kNotTrusted : status;
}

TlsStream::Status TlsStream::Write(const std::string& text) {
  const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
  for (size_t sent = 0; sent < text.size();) {
    int count = 0;
    const Status status =
        Repeat([&] { return mbedtls_ssl_write(&session_->ssl, bytes + sent, text.size() - sent); },
               &count);
    if (status != Status::kOk)
      return status;
    sent += size_t(count);
  }
  return Status::kOk;
}

TlsStream::Status TlsStream::Read(uint8_t* data, size_t capacity, size_t* received) {
  int count = 0;
  const Status status =
      Repeat([&] { return mbedtls_ssl_read(&session_->ssl, data, capacity); }, &count);
  if (count == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || (status == Status::kOk && count == 0))
    return Status::kClosed;
  *received = status == Status::kOk ? size_t(count) : 0;
  return status;
}

}  // namespace recomp::update
