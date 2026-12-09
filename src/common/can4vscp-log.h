// can4vscp-log.h:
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

#if !defined(CAN4VSCP_LOG_H__INCLUDED_)
#define CAN4VSCP_LOG_H__INCLUDED_

#include <stdint.h>

#include <memory>
#include <string>

#include <spdlog/spdlog.h>

// Default target port for UDP debug output
#define CAN4VSCP_UDP_DEBUG_DEFAULT_PORT 9999

// Default target host for UDP debug output
#define CAN4VSCP_UDP_DEBUG_DEFAULT_HOST "127.0.0.1"

/*!
    Logging setup for one driver instance
*/
struct can4vscp_log_config {
  /// Log level for the host program's standard log output
  spdlog::level::level_enum stdLevel = spdlog::level::info;

  /// Log level for syslog (not on Windows). off disables syslog.
  spdlog::level::level_enum syslogLevel = spdlog::level::info;

  /// Send debug output as UDP datagrams
  bool bUdp = false;

  /// UDP target host name or address
  std::string udpHost = CAN4VSCP_UDP_DEBUG_DEFAULT_HOST;

  /// UDP target port
  uint16_t udpPort = CAN4VSCP_UDP_DEBUG_DEFAULT_PORT;
};

/*!
    Create a logger for a driver instance.

    The logger writes to the sinks of spdlog's default logger (the
    standard log output) at stdLevel, to syslog at syslogLevel and, if
    enabled, to a UDP target at debug level. Each UDP datagram is one
    log line on the form "level: message". The logger is not registered
    with spdlog, so it never replaces or changes the host program's
    loggers.

    @param config Logging setup.
    @return The logger. Never NULL.
*/
std::shared_ptr<spdlog::logger>
can4vscp_createLogger(const can4vscp_log_config &config);

/*!
    Parse a log level name: "trace", "debug", "info", "warn"/"warning",
    "err"/"error", "critical" or "off".

    @param pLevel Level name. NULL or empty gives defaultLevel.
    @param defaultLevel Level to use for a missing or unknown name.
    @return The log level.
*/
spdlog::level::level_enum
can4vscp_parseLogLevel(const char *pLevel, spdlog::level::level_enum defaultLevel);

#endif // CAN4VSCP_LOG_H__INCLUDED_
