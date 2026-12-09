// can4vscp-log.cpp:
//
// Logging for the CAN4VSCP driver: a per driver instance spdlog logger
// with optional syslog and UDP debug output.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version
// 2 of the License, or (at your option) any later version.
//
// This file is part of the VSCP (http://www.vscp.org)
//
// Copyright (C) 2000-2026 Ake Hedman and contributors, [the VSCP project](https://www.vscp.org)
//
// This file is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this file see the file COPYING.  If not, write to
// the Free Software Foundation, 59 Temple Place - Suite 330,
// Boston, MA 02111-1307, USA.
//

#ifdef WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <syslog.h>
#include <unistd.h>
#endif

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <mutex>
#include <vector>

#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/dist_sink.h>

#include "can4vscp-log.h"

namespace {

///////////////////////////////////////////////////////////////////////////////
// UdpDebugSink
//
// Sends each log line as one UDP datagram on the form "level: message".
// The target can be a host name or an IPv4/IPv6 address. Send errors are
// ignored: debug output must never disturb the driver.
//

class UdpDebugSink : public spdlog::sinks::base_sink<std::mutex> {
public:
  UdpDebugSink(const std::string &host, uint16_t port)
  {
    set_formatter(spdlog::details::make_unique<spdlog::pattern_formatter>(
      "%l: %v", spdlog::pattern_time_type::local, std::string("")));

#ifdef WIN32
    WSADATA wsaData;
    m_bWsaInit = (0 == WSAStartup(MAKEWORD(2, 2), &wsaData));
    if (!m_bWsaInit) {
      return;
    }
#endif

    char szPort[8];
    snprintf(szPort, sizeof(szPort), "%u", (unsigned) port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;

    struct addrinfo *pres = NULL;
    if ((0 != getaddrinfo(host.c_str(), szPort, &hints, &pres)) || (NULL == pres)) {
      return;
    }

    for (struct addrinfo *p = pres; NULL != p; p = p->ai_next) {
      // Copy the address with its own type (IPv4 or IPv6 only)
      if (NULL == p->ai_addr) {
        continue;
      }
      if ((AF_INET == p->ai_family) && (p->ai_addrlen >= (socklen_t) sizeof(struct sockaddr_in))) {
        *reinterpret_cast<struct sockaddr_in *>(&m_addr) = *reinterpret_cast<const struct sockaddr_in *>(p->ai_addr);
        m_addrlen = (socklen_t) sizeof(struct sockaddr_in);
      }
      else if ((AF_INET6 == p->ai_family) && (p->ai_addrlen >= (socklen_t) sizeof(struct sockaddr_in6))) {
        *reinterpret_cast<struct sockaddr_in6 *>(&m_addr) =
          *reinterpret_cast<const struct sockaddr_in6 *>(p->ai_addr);
        m_addrlen = (socklen_t) sizeof(struct sockaddr_in6);
      }
      else {
        continue;
      }

      m_sock = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
      if (isSocketValid()) {
        // Debug output is best effort: never block a driver thread on
        // a full send buffer, drop the datagram instead
#ifdef WIN32
        u_long nonBlocking = 1;
        ioctlsocket(m_sock, FIONBIO, &nonBlocking);
#else
        const int flags = fcntl(m_sock, F_GETFL, 0);
        if (flags >= 0) {
          fcntl(m_sock, F_SETFL, flags | O_NONBLOCK);
        }
#endif
        break;
      }
    }

    freeaddrinfo(pres);
  }

  ~UdpDebugSink() override
  {
#ifdef WIN32
    if (isSocketValid()) {
      closesocket(m_sock);
    }
    if (m_bWsaInit) {
      WSACleanup();
    }
#else
    if (isSocketValid()) {
      ::close(m_sock);
    }
#endif
  }

  /// True if the target was resolved and a socket created
  bool isReady() const { return isSocketValid(); }

protected:
  void sink_it_(const spdlog::details::log_msg &msg) override
  {
    if (!isSocketValid()) {
      return;
    }

    spdlog::memory_buf_t formatted;
    formatter_->format(msg, formatted);

    (void) ::sendto(m_sock,
                    formatted.data(),
#ifdef WIN32
                    static_cast<int>(formatted.size()),
#else
                    formatted.size(),
#endif
                    0,
                    reinterpret_cast<const struct sockaddr *>(&m_addr),
                    m_addrlen);
  }

  void flush_() override {}

private:
#ifdef WIN32
  bool isSocketValid() const { return (INVALID_SOCKET != m_sock); }
  SOCKET m_sock   = INVALID_SOCKET;
  bool m_bWsaInit = false;
#else
  bool isSocketValid() const { return (m_sock >= 0); }
  int m_sock = -1;
#endif
  struct sockaddr_storage m_addr = {};
  socklen_t m_addrlen            = 0;
};

#ifndef WIN32

///////////////////////////////////////////////////////////////////////////////
// SyslogSink
//
// Writes to syslog with ::syslog() only. spdlog's own syslog sink calls
// openlog()/closelog(), which would change the host program's syslog
// identity, so it is not used.
//

class SyslogSink : public spdlog::sinks::base_sink<std::mutex> {
public:
  SyslogSink()
  {
    set_formatter(spdlog::details::make_unique<spdlog::pattern_formatter>(
      "%v", spdlog::pattern_time_type::local, std::string("")));
  }

protected:
  void sink_it_(const spdlog::details::log_msg &msg) override
  {
    spdlog::memory_buf_t formatted;
    formatter_->format(msg, formatted);
    formatted.push_back('\0');
    ::syslog(priority(msg.level), "%s", formatted.data());
  }

  void flush_() override {}

private:
  static int priority(spdlog::level::level_enum level)
  {
    switch (level) {
      case spdlog::level::trace:
      case spdlog::level::debug:
        return LOG_DEBUG;
      case spdlog::level::warn:
        return LOG_WARNING;
      case spdlog::level::err:
        return LOG_ERR;
      case spdlog::level::critical:
        return LOG_CRIT;
      case spdlog::level::info:
      default:
        return LOG_INFO;
    }
  }
};

#endif

///////////////////////////////////////////////////////////////////////////////
// equalsNoCase
//

bool
equalsNoCase(const char *a, const char *b)
{
  while (*a && *b) {
    if (tolower((unsigned char) *a) != tolower((unsigned char) *b)) {
      return false;
    }
    a++;
    b++;
  }
  return (*a == *b);
}

} // namespace

///////////////////////////////////////////////////////////////////////////////
// can4vscp_parseLogLevel
//

spdlog::level::level_enum
can4vscp_parseLogLevel(const char *pLevel, spdlog::level::level_enum defaultLevel)
{
  if ((NULL == pLevel) || !*pLevel) {
    return defaultLevel;
  }
  if (equalsNoCase(pLevel, "trace")) {
    return spdlog::level::trace;
  }
  if (equalsNoCase(pLevel, "debug")) {
    return spdlog::level::debug;
  }
  if (equalsNoCase(pLevel, "info")) {
    return spdlog::level::info;
  }
  if (equalsNoCase(pLevel, "warn") || equalsNoCase(pLevel, "warning")) {
    return spdlog::level::warn;
  }
  if (equalsNoCase(pLevel, "err") || equalsNoCase(pLevel, "error")) {
    return spdlog::level::err;
  }
  if (equalsNoCase(pLevel, "critical")) {
    return spdlog::level::critical;
  }
  if (equalsNoCase(pLevel, "off")) {
    return spdlog::level::off;
  }
  return defaultLevel;
}

///////////////////////////////////////////////////////////////////////////////
// can4vscp_createLogger
//

std::shared_ptr<spdlog::logger>
can4vscp_createLogger(const can4vscp_log_config &config)
{
  std::vector<spdlog::sink_ptr> sinks;
  spdlog::level::level_enum minLevel = spdlog::level::off;

  // Standard log output: the sinks of the default logger, filtered at
  // our own level so the default logger itself is left untouched
  std::shared_ptr<spdlog::logger> defaultLogger = spdlog::default_logger();
  if ((nullptr != defaultLogger) && (spdlog::level::off != config.stdLevel)) {
    auto stdSink = std::make_shared<spdlog::sinks::dist_sink_mt>(defaultLogger->sinks());
    stdSink->set_level(config.stdLevel);
    sinks.push_back(stdSink);
    minLevel = std::min(minLevel, config.stdLevel);
  }

#ifndef WIN32
  if (spdlog::level::off != config.syslogLevel) {
    auto syslogSink = std::make_shared<SyslogSink>();
    syslogSink->set_level(config.syslogLevel);
    sinks.push_back(syslogSink);
    minLevel = std::min(minLevel, config.syslogLevel);
  }
#endif

  bool bUdpFailed = false;
  if (config.bUdp) {
    auto udpSink = std::make_shared<UdpDebugSink>(config.udpHost, config.udpPort);
    bUdpFailed   = !udpSink->isReady();
    if (udpSink->isReady()) {
      udpSink->set_level(spdlog::level::debug);
      sinks.push_back(udpSink);
      minLevel = std::min(minLevel, spdlog::level::debug);
    }
  }

  auto logger = std::make_shared<spdlog::logger>("vscpl1drv-can4vscp", sinks.begin(), sinks.end());
  logger->set_level(minLevel);

  if (bUdpFailed) {
    logger->warn("[vscpl1drv-can4vscp] UDP debug target {}:{} could not be resolved, no UDP output",
                 config.udpHost,
                 config.udpPort);
  }
  return logger;
}
