// test-can4vscpobj.cpp
//
// Test application for the CCan4VSCPObj class.
//
// Part 1 tests pure logic (protocol framing, CRC, filter/mask and
// error paths) without any hardware.
//
// Part 2 emulates a CAN4VSCP adapter on the master side of a
// pseudo-terminal (pty) and drives the real driver object end-to-end:
// open, command/caps handshake, transmit, loopback receive and close.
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

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <canal.h>
#include <crc8.h>

#include "can4vscp-log.h"
#include "vscp-can4vscp-serial.h"
#include "can4vscp-serial-speed.h"
#include "can4vscpobj.h"

// ---------------------------------------------------------------------------
// Tiny test framework
// ---------------------------------------------------------------------------

static int gTestCount = 0;
static int gFailCount = 0;

static void
check(bool ok, const char *fmt, ...)
{
  char msg[512];
  va_list args;
  va_start(args, fmt);
  vsnprintf(msg, sizeof(msg), fmt, args);
  va_end(args);

  gTestCount++;
  if (ok) {
    printf("  [PASS] %s\n", msg);
  }
  else {
    gFailCount++;
    printf("  [FAIL] %s\n", msg);
  }
}

static void
section(const char *name)
{
  printf("\n=== %s ===\n", name);
}

// ---------------------------------------------------------------------------
// CAN4VSCP adapter emulator
//
// Runs on the pty master. Parses DLE-stuffed frames from the driver,
// checks CRC and answers like a real CAN4VSCP adapter:
//   - COMMAND (255)      -> COMMAND_REPLY (254), payload {0, cmdcode}
//   - CAPS_REQUEST (8)   -> CAPS_RESPONSE (9), 4 byte capabilities
//   - CONFIGURE (3)      -> ACK (251), payload {0, configcode}. A baud
//                           rate configuration also switches the
//                           emulated adapter to the new rate, like the
//                           real firmware does after the ACK. With
//                           emptyConfigReply the ACK has no payload, as
//                           from the Frankfurt RS-232.
//   - CANAL (2)          -> ACK (251) + frame looped back as a received
//                           CANAL frame so that readMsg() gets it
// ---------------------------------------------------------------------------

class AdapterEmulator {
public:
  explicit AdapterEmulator(int fdMaster)
    : m_fd(fdMaster)
  {
  }

  void start()
  {
    m_bRun = true;
    m_thread = std::thread(&AdapterEmulator::run, this);
  }

  // Emulate a power cycle: the adapter starts at 115200 baud again
  void resetAdapter() { m_adapterBaud = 115200; }

  uint32_t adapterBaud() const { return m_adapterBaud; }

  void stop()
  {
    m_bRun = false;
    if (m_thread.joinable()) {
      m_thread.join();
    }
  }

  // Statistics collected by the emulator
  std::atomic<int> cntNoop{ 0 };      // NOOP commands seen
  std::atomic<int> cntOpen{ 0 };      // OPEN commands seen
  std::atomic<int> cntClose{ 0 };     // CLOSE commands seen
  std::atomic<int> cntCaps{ 0 };      // Capability requests seen
  std::atomic<int> cntCanal{ 0 };     // CANAL frames seen
  std::atomic<int> cntConfig{ 0 };    // CONFIGURE frames seen
  std::atomic<int> cntBaudConfig{ 0 }; // Baud rate CONFIGURE frames seen
  std::atomic<int> lastBaudCode{ -1 }; // Code in the last baud rate CONFIGURE
  std::atomic<int> lastConfigSize{ -1 }; // Declared payload size of last CONFIGURE
  std::atomic<int> cntCrcErrors{ 0 }; // Frames with bad CRC

  // Behaviour switches
  std::atomic<bool> capsTruncated{ false }; // Send a truncated CAPS_RESPONSE
  std::atomic<bool> emptyConfigReply{ false }; // ACK/NACK to CONFIGURE without payload
  std::atomic<bool> refuseConfig{ false };     // NACK every CONFIGURE

private:
  void writeAll(const uint8_t *pbuf, size_t len)
  {
    size_t pos = 0;
    while (pos < len) {
      ssize_t n = write(m_fd, pbuf + pos, len - pos);
      if (n <= 0) {
        if ((EAGAIN == errno) || (EINTR == errno)) {
          usleep(1000);
          continue;
        }
        return;
      }
      pos += (size_t)n;
    }
  }

  void sendFrame(uint8_t frameType,
                 uint8_t channel,
                 uint8_t seq,
                 uint16_t declaredSizePayload,
                 const uint8_t *pPayload,
                 uint16_t lenPayload)
  {
    uint8_t buf[1024];
    const uint16_t len = vscp_can4vscp_build_frame(
      buf, frameType, channel, seq, declaredSizePayload, pPayload, lenPayload);
    writeAll(buf, len);
  }

  // A complete destuffed frame is in m_frame (type ... payload crc)
  void handleFrame()
  {
    if (m_frame.size() < 6) {
      return; // Runt frame
    }

    if (!vscp_can4vscp_check_crc(m_frame.data(), (uint16_t)m_frame.size())) {
      cntCrcErrors++;
      return;
    }

    const uint8_t frameType = m_frame[VSCP_SERIAL_DRIVER_POS_FRAME_TYPE];
    const uint8_t channel = m_frame[VSCP_SERIAL_DRIVER_POS_FRAME_CHANNEL];
    const uint8_t seq = m_frame[VSCP_SERIAL_DRIVER_POS_FRAME_SEQUENCY];
    const uint16_t sizePayload =
      ((uint16_t)m_frame[VSCP_SERIAL_DRIVER_POS_FRAME_SIZE_PAYLOAD_MSB]
       << 8) +
      m_frame[VSCP_SERIAL_DRIVER_POS_FRAME_SIZE_PAYLOAD_LSB];
    const uint8_t *payload = m_frame.data() + VSCP_SERIAL_DRIVER_POS_FRAME_PAYLOAD;

    switch (frameType) {

      case 255: { // VSCP_SERIAL_DRIVER_FRAME_TYPE_COMMAND
        const uint8_t cmdcode = payload[0];
        switch (cmdcode) {
          case VSCP_CAN4VSCP_COMMAND_NOOP:
            cntNoop++;
            break;
          case VSCP_CAN4VSCP_COMMAND_OPEN:
          case VSCP_CAN4VSCP_COMMAND_LISTEN:
          case VSCP_CAN4VSCP_COMMAND_LOOPBACK:
            cntOpen++;
            break;
          case VSCP_CAN4VSCP_COMMAND_CLOSE:
            cntClose++;
            break;
          default:
            break;
        }
        // COMMAND_REPLY (254): payload = {0 == OK, cmdcode}
        const uint8_t reply[2] = { 0, cmdcode };
        sendFrame(254, channel, seq, 2, reply, 2);
        break;
      }

      case 8: { // VSCP_SERIAL_DRIVER_FRAME_TYPE_CAPS_REQUEST
        cntCaps++;
        // CAPS_RESPONSE (9): maxVscpFrames=2, maxCanalFrames=10.
        // capsTruncated sends a reply that declares two bytes but holds
        // one, with a valid CRC.
        const uint8_t caps[4] = { 0, 2, 0, 10 };
        if (capsTruncated) {
          sendFrame(9, channel, seq, 2, caps, 1);
        }
        else {
          sendFrame(9, channel, seq, 4, caps, 4);
        }
        break;
      }

      case 3: { // VSCP_SERIAL_DRIVER_FRAME_TYPE_CONFIGURE
        cntConfig++;
        lastConfigSize = sizePayload;
        // ACK (251) or NACK (252): payload = {0, configcode} or empty
        const uint8_t reply[2]   = { 0, payload[0] };
        const uint16_t sizeReply = emptyConfigReply ? 0 : 2;
        sendFrame(refuseConfig ? 252 : 251, channel, seq, sizeReply, reply, sizeReply);
        if (refuseConfig) {
          break;
        }
        // Like the firmware: switch rate after the ACK has been sent
        if ((VSCP_CAN4VSCP_CONFIG_BAUDRATE == payload[0]) && (2 == sizePayload)) {
          cntBaudConfig++;
          lastBaudCode = payload[1];
          const uint32_t baud = vscp_can4vscp_baudrate_from_code(payload[1]);
          if (baud) {
            m_adapterBaud = baud;
          }
        }
        break;
      }

      case 2: { // VSCP_SERIAL_DRIVER_FRAME_TYPE_CANAL
        cntCanal++;

        // Driver frame payload: id(4) + data. dlc is implicit.
        if (sizePayload < 4) {
          break;
        }
        const uint8_t dlc = (uint8_t)(sizePayload - 4);

        // ACK the transmission
        sendFrame(251, channel, seq, 0, NULL, 0);

        // Loop the frame back as a frame received from the CAN bus.
        // Received CANAL frame payload: id(4) + dlc(1) + data.
        uint8_t loop[4 + 1 + 8];
        memcpy(loop, payload, 4); // id
        loop[4] = dlc;
        if (dlc) {
          memcpy(loop + 5, payload + 4, (dlc > 8) ? 8 : dlc);
        }
        sendFrame(2, 0, m_txseq++, (uint16_t)(4 + 1 + dlc), loop, (uint16_t)(4 + 1 + dlc));
        break;
      }

      default:
        break;
    }
  }

  void feed(uint8_t c)
  {
    if (!m_bInFrame) {
      if (m_bLastWasDLE && (STX == c)) {
        m_bInFrame = true;
        m_frame.clear();
      }
      m_bLastWasDLE = (DLE == c);
      return;
    }

    if (m_bPendingDLE) {
      m_bPendingDLE = false;
      if (DLE == c) {
        m_frame.push_back(DLE); // Stuffed data byte
      }
      else if (ETX == c) {
        m_bInFrame = false;
        m_bLastWasDLE = false;
        handleFrame();
      }
      else if (STX == c) {
        m_frame.clear(); // Frame restart
      }
      else {
        m_bInFrame = false; // Protocol error
        m_bLastWasDLE = false;
      }
      return;
    }

    if (DLE == c) {
      m_bPendingDLE = true;
    }
    else {
      m_frame.push_back(c);
    }
  }

  void run()
  {
    uint8_t buf[256];

    while (m_bRun) {

      struct pollfd pfd;
      pfd.fd = m_fd;
      pfd.events = POLLIN;

      const int rv = poll(&pfd, 1, 20);
      if (rv <= 0) {
        continue;
      }

      const ssize_t n = read(m_fd, buf, sizeof(buf));
      if (n <= 0) {
        continue;
      }

#ifdef __linux__
      // Bytes sent at another rate than the adapter runs at are garbage
      // to the adapter: drop them and lose any partial frame
      uint32_t hostBaud = 0;
      if (can4vscp_getSerialSpeed(m_fd, &hostBaud) && (hostBaud != m_adapterBaud)) {
        m_bInFrame    = false;
        m_bPendingDLE = false;
        m_bLastWasDLE = false;
        continue;
      }
#endif

      for (ssize_t i = 0; i < n; i++) {
        feed(buf[i]);
      }
    }
  }

  int m_fd;
  std::atomic<bool> m_bRun{ false };
  std::thread m_thread;

  // Frame parser state
  std::vector<uint8_t> m_frame;
  bool m_bInFrame = false;
  bool m_bPendingDLE = false;
  bool m_bLastWasDLE = false;

  uint8_t m_txseq = 0; // Sequence for frames sent to the driver

  std::atomic<uint32_t> m_adapterBaud{ 115200 }; // Rate the emulated adapter runs at
};

// ---------------------------------------------------------------------------
// Part 1: Pure logic tests (no hardware, no pty)
// ---------------------------------------------------------------------------

static void
testProtocolFraming()
{
  section("Protocol framing and CRC");

  uint8_t frame[128];
  const uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04 };

  // Simple frame round trip
  uint16_t len = vscp_can4vscp_build_frame(frame, 2, 0, 42, 4, payload, 4);
  check(len == (2 + 5 + 4 + 1 + 2), "buildFrame length is %u for 4 byte payload", len);
  check(DLE == frame[0] && STX == frame[1], "frame starts with DLE STX");
  check(DLE == frame[len - 2] && ETX == frame[len - 1], "frame ends with DLE ETX");
  check(frame[2] == 2 && frame[3] == 0 && frame[4] == 42,
        "frame header holds type, channel and sequence");

  // CRC check on the destuffed content (type..payload crc)
  check(0 != vscp_can4vscp_check_crc(frame + 2, (uint16_t)(len - 4)),
        "checkCRC accepts a valid frame");

  // Corrupt one payload byte - CRC must fail
  uint8_t bad[128];
  memcpy(bad, frame, len);
  bad[7] ^= 0xff;
  check(0 == vscp_can4vscp_check_crc(bad + 2, (uint16_t)(len - 4)),
        "checkCRC rejects a corrupted frame");

  // Zero length is invalid
  check(0 == vscp_can4vscp_check_crc(frame, 0), "checkCRC rejects zero length");

  // DLE byte stuffing: a payload containing DLE must be escaped
  const uint8_t dlePayload[] = { DLE, DLE, 0x55 };
  len = vscp_can4vscp_build_frame(frame, 2, 0, 1, 3, dlePayload, 3);
  int cntDLE = 0;
  for (uint16_t i = 2; i < (uint16_t)(len - 2); i++) {
    if (DLE == frame[i]) {
      cntDLE++;
    }
  }
  check(cntDLE >= 4, "DLE payload bytes are byte stuffed (%d DLE in body)", cntDLE);

  // addWithEscape
  uint8_t buf[4];
  uint8_t crc = 0;
  check(2 == vscp_can4vscp_add_escaped(buf, DLE, &crc), "addWithEscape doubles DLE");
  check(DLE == buf[0] && DLE == buf[1], "escaped DLE is DLE DLE");
  crc = 0;
  check(1 == vscp_can4vscp_add_escaped(buf, 0x55, &crc), "addWithEscape passes normal byte");
}

static void
testFilterMask()
{
  section("Filter and mask logic");

  CCan4VSCPObj obj;

  canalMsg msg;
  memset(&msg, 0, sizeof(msg));
  msg.id = 0x12345;
  msg.flags = CANAL_IDFLAG_EXTENDED;

  // Default: mask == 0 lets everything through
  check(obj.doFilter(&msg), "mask 0 accepts every id");

  check(CANAL_ERROR_SUCCESS == obj.setMask(0xffffffff), "setMask returns success");
  check(CANAL_ERROR_SUCCESS == obj.setFilter(0), "setFilter returns success");

  // filter 0 with full mask rejects a non matching id
  check(!obj.doFilter(&msg), "full mask with filter 0 rejects nonzero id");

  // Back to open filter
  obj.setMask(0);
  check(obj.doFilter(&msg), "resetting mask to 0 accepts the id again");

  // Bit 31 of the filtered id is the extended flag
  obj.setMask(0x80000000);
  obj.setFilter(0x80000000);
  msg.flags = CANAL_IDFLAG_EXTENDED;
  check(obj.doFilter(&msg), "extended-only filter accepts an extended frame");
  msg.flags = CANAL_IDFLAG_STANDARD;
  msg.id    = 0x123;
  check(!obj.doFilter(&msg), "extended-only filter rejects a standard frame");

  // Bit 30 of the filtered id is the RTR flag
  obj.setMask(0x40000000);
  obj.setFilter(0);
  msg.flags = CANAL_IDFLAG_EXTENDED;
  check(obj.doFilter(&msg), "no-RTR filter accepts a data frame");
  msg.flags = CANAL_IDFLAG_EXTENDED | CANAL_IDFLAG_RTR;
  check(!obj.doFilter(&msg), "no-RTR filter rejects an RTR frame");
}

// Put a destuffed frame (type, channel, seq, size, payload, crc) in the
// driver receive buffer as if the state machine had just received it
static void
loadReceivedFrame(CCan4VSCPObj &obj,
                  uint8_t frameType,
                  uint16_t declaredSize,
                  const uint8_t *pPayload,
                  uint16_t lenPayload)
{
  uint16_t pos = 0;
  obj.m_bufferMsgRcv[pos++] = frameType;
  obj.m_bufferMsgRcv[pos++] = 0;
  obj.m_bufferMsgRcv[pos++] = 0;
  obj.m_bufferMsgRcv[pos++] = (uint8_t)(declaredSize >> 8);
  obj.m_bufferMsgRcv[pos++] = (uint8_t)(declaredSize & 0xff);
  memcpy(obj.m_bufferMsgRcv + pos, pPayload, lenPayload);
  pos += lenPayload;
  uint8_t crc = 0;
  for (uint16_t i = 0; i < pos; i++) {
    crc8(&crc, obj.m_bufferMsgRcv[i]);
  }
  obj.m_bufferMsgRcv[pos++] = crc;
  obj.m_lengthMsgRcv        = pos;
}

static void
testReceiveParsing()
{
  section("Receive frame parsing");

  CCan4VSCPObj obj;
  obj.m_bOpen = true; // Allow readMsg without a device
  canalMsg rx;

  // Multi frame: two CANAL frames with different ids
  const uint8_t multi[] = { 0x00, 0x00, 0x01, 0x11, 1, 0xAA,
                            0x00, 0x00, 0x02, 0x22, 2, 0xBB, 0xCC };
  loadReceivedFrame(obj, VSCP_SERIAL_DRIVER_FRAME_TYPE_MULTI_FRAME_CANAL,
                    sizeof(multi), multi, sizeof(multi));
  obj.receiveCanalPayload();
  check(2 == obj.dataAvailable(), "multi frame gives two messages (got %d)", obj.dataAvailable());
  memset(&rx, 0, sizeof(rx));
  obj.readMsg(&rx);
  check(0x111 == rx.id && 1 == rx.sizeData && 0xAA == rx.data[0], "first multi frame id/data");
  memset(&rx, 0, sizeof(rx));
  obj.readMsg(&rx);
  check(0x222 == rx.id && 2 == rx.sizeData && 0xCC == rx.data[1],
        "second multi frame has its own id (0x%lX)", rx.id);

  // Timestamped frame: all 32 timestamp bits are kept
  const uint8_t ts[] = { 0x00, 0x00, 0x03, 0x33, 0xF1, 0x23, 0x45, 0x67, 0 };
  loadReceivedFrame(obj, VSCP_SERIAL_DRIVER_FRAME_TYPE_CANAL_TIMESTAMP, sizeof(ts), ts, sizeof(ts));
  obj.receiveCanalPayload();
  memset(&rx, 0, sizeof(rx));
  check(CANAL_ERROR_SUCCESS == obj.readMsg(&rx), "timestamped frame received");
  check(0x333 == rx.id && 0xF1234567 == rx.timestamp,
        "timestamp is 0xF1234567 (got 0x%lX)", rx.timestamp);

  // Declared size larger than what was received: only whole frames
  canalStatistics stats;
  obj.getStatistics(&stats);
  const unsigned long overruns = stats.cntOverruns;
  const uint8_t shortPayload[] = { 0x00, 0x00, 0x04, 0x44, 1, 0x01, 0x00, 0x00 };
  loadReceivedFrame(obj, VSCP_SERIAL_DRIVER_FRAME_TYPE_MULTI_FRAME_CANAL,
                    0xffff, shortPayload, sizeof(shortPayload));
  obj.receiveCanalPayload();
  check(1 == obj.dataAvailable(), "truncated payload gives only the complete frame (got %d)",
        obj.dataAvailable());
  obj.getStatistics(&stats);
  check(stats.cntOverruns > overruns, "truncated payload is counted as an overrun");
  obj.readMsg(&rx);

  // dlc above 8 is rejected
  const uint8_t badDlc[] = { 0x00, 0x00, 0x05, 0x55, 9, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
  loadReceivedFrame(obj, VSCP_SERIAL_DRIVER_FRAME_TYPE_CANAL, sizeof(badDlc), badDlc, sizeof(badDlc));
  obj.receiveCanalPayload();
  check(0 == obj.dataAvailable(), "frame with dlc 9 is dropped");

  obj.m_bOpen = false;
}

static void
testErrorPaths()
{
  section("Error paths on a closed driver object");

  CCan4VSCPObj obj;
  canalMsg msg;
  memset(&msg, 0, sizeof(msg));
  canalStatus status;
  canalStatistics stats;

  check(CANAL_ERROR_PARAMETER == obj.writeMsg(NULL), "writeMsg(NULL) -> PARAMETER");
  msg.sizeData = 9;
  check(CANAL_ERROR_PARAMETER == obj.writeMsg(&msg), "writeMsg with 9 data bytes -> PARAMETER");
  check(CANAL_ERROR_PARAMETER == obj.writeMsgBlocking(&msg, 10),
        "writeMsgBlocking with 9 data bytes -> PARAMETER");
  msg.sizeData = 0;
  check(CANAL_ERROR_NOT_OPEN == obj.writeMsg(&msg), "writeMsg on closed -> NOT_OPEN");
  check(CANAL_ERROR_PARAMETER == obj.readMsg(NULL), "readMsg(NULL) -> PARAMETER");
  check(CANAL_ERROR_NOT_OPEN == obj.readMsg(&msg), "readMsg on closed -> NOT_OPEN");
  check(CANAL_ERROR_NOT_OPEN == obj.readMsgBlocking(&msg, 10),
        "readMsgBlocking on closed -> NOT_OPEN");
  check(CANAL_ERROR_NOT_OPEN == obj.writeMsgBlocking(&msg, 10),
        "writeMsgBlocking on closed -> NOT_OPEN");
  check(CANAL_ERROR_PARAMETER == obj.getStatus(NULL), "getStatus(NULL) -> PARAMETER");
  check(CANAL_ERROR_NOT_OPEN == obj.getStatus(&status), "getStatus on closed -> NOT_OPEN");
  check(CANAL_ERROR_PARAMETER == obj.getStatistics(NULL),
        "getStatistics(NULL) -> PARAMETER");
  check(CANAL_ERROR_SUCCESS == obj.getStatistics(&stats),
        "getStatistics works without open");
  check(0 == obj.dataAvailable(), "dataAvailable is 0 on closed driver");
  check(CANAL_ERROR_SUCCESS == obj.close(), "close on a never opened object is a no-op");
}

// ---------------------------------------------------------------------------
// Part 2: End-to-end test against the pty adapter emulator
// ---------------------------------------------------------------------------

// Send one frame and wait for it to be looped back by the emulator
static bool
loopbackWorks(CCan4VSCPObj &obj, unsigned long id)
{
  canalMsg tx;
  memset(&tx, 0, sizeof(tx));
  tx.id       = id;
  tx.flags    = CANAL_IDFLAG_EXTENDED;
  tx.sizeData = 2;
  tx.data[0]  = 0xA5;
  tx.data[1]  = 0x5A;
  if (CANAL_ERROR_SUCCESS != obj.writeMsg(&tx)) {
    return false;
  }

  canalMsg rx;
  memset(&rx, 0, sizeof(rx));
  if (CANAL_ERROR_SUCCESS != obj.readMsgBlocking(&rx, 3000)) {
    return false;
  }
  return (id == (rx.id & 0x1fffffff)) && (2 == rx.sizeData) && (0xA5 == rx.data[0]);
}

// Open a UDP socket on 127.0.0.1. Port 0 picks a free port.
// Returns the socket or -1, and the bound port in *pPort.
static int
openUdpListener(uint16_t port, uint16_t *pPort)
{
  const int sock = socket(AF_INET, SOCK_DGRAM, 0);
  if (sock < 0) {
    return -1;
  }

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port        = htons(port);
  if (0 != bind(sock, (struct sockaddr *) &addr, sizeof(addr))) {
    ::close(sock);
    return -1;
  }

  socklen_t len = sizeof(addr);
  getsockname(sock, (struct sockaddr *) &addr, &len);
  *pPort = ntohs(addr.sin_port);

  struct timeval tv = { 0, 200000 };
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  return sock;
}

// Open a UDP socket on ::1 with a free port. Returns the socket or -1.
static int
openUdp6Listener(uint16_t *pPort)
{
  const int sock = socket(AF_INET6, SOCK_DGRAM, 0);
  if (sock < 0) {
    return -1;
  }

  struct sockaddr_in6 addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin6_family = AF_INET6;
  addr.sin6_addr   = in6addr_loopback;
  addr.sin6_port   = 0;
  if (0 != bind(sock, (struct sockaddr *) &addr, sizeof(addr))) {
    ::close(sock);
    return -1;
  }

  socklen_t len = sizeof(addr);
  getsockname(sock, (struct sockaddr *) &addr, &len);
  *pPort = ntohs(addr.sin6_port);

  struct timeval tv = { 0, 200000 };
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  return sock;
}

// Read datagrams until one starts with prefix or timeoutMs passes
static bool
waitForDatagram(int sock, const std::string &prefix, std::string *pLine, int timeoutMs)
{
  for (int waited = 0; waited < timeoutMs; waited += 200) {
    char buf[1024];
    const ssize_t n = recv(sock, buf, sizeof(buf), 0);
    if (n > 0) {
      const std::string line(buf, (size_t) n);
      if (0 == line.compare(0, prefix.size(), prefix)) {
        *pLine = line;
        return true;
      }
    }
  }
  return false;
}

static void
testLiveDriver()
{
  section("End-to-end driver test on emulated adapter (pty)");

  // Create the pseudo terminal pair
  const int fdMaster = posix_openpt(O_RDWR | O_NOCTTY);
  if ((fdMaster < 0) || (0 != grantpt(fdMaster)) || (0 != unlockpt(fdMaster))) {
    check(false, "unable to create pty pair");
    return;
  }

  const char *pSlaveName = ptsname(fdMaster);
  if (NULL == pSlaveName) {
    check(false, "unable to get pty slave name");
    ::close(fdMaster);
    return;
  }
  printf("  Emulated adapter on %s\n", pSlaveName);

  AdapterEmulator emulator(fdMaster);
  emulator.start();

  {
    CCan4VSCPObj obj;

    // Config string: "device;baudcode" - baud code 0 == 115200
    std::string config = std::string(pSlaveName) + ";0";

    check(CANAL_ERROR_SUCCESS ==
            obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
          "open succeeds against emulated adapter");
    check(obj.m_bOpen, "driver reports open state");
    check(emulator.cntNoop > 0, "emulator received initial NOOP command");
    check(emulator.cntCaps > 0, "emulator received capabilities request");
    check(emulator.cntOpen > 0, "emulator received OPEN command");
    check(2 == obj.m_caps.maxVscpFrames, "capabilities: maxVscpFrames == 2");
    check(10 == obj.m_caps.maxCanalFrames, "capabilities: maxCanalFrames == 10");

    canalStatus status;
    check(CANAL_ERROR_SUCCESS == obj.getStatus(&status), "getStatus on open driver");

    // Transmit a frame - the emulator loops it back
    canalMsg tx;
    memset(&tx, 0, sizeof(tx));
    tx.id = 0x0a123456 & 0x1fffffff;
    tx.flags = CANAL_IDFLAG_EXTENDED;
    tx.sizeData = 5;
    tx.data[0] = 0x11;
    tx.data[1] = 0x22;
    tx.data[2] = 0x33;
    tx.data[3] = 0x44;
    tx.data[4] = 0x55;

    check(CANAL_ERROR_SUCCESS == obj.writeMsg(&tx), "writeMsg succeeds");

    canalMsg rx;
    memset(&rx, 0, sizeof(rx));
    const int rvRead = obj.readMsgBlocking(&rx, 3000);
    check(CANAL_ERROR_SUCCESS == rvRead, "readMsgBlocking got looped back frame (rv=%d)", rvRead);
    if (CANAL_ERROR_SUCCESS == rvRead) {
      check(tx.id == (rx.id & 0x1fffffff), "looped back id matches (0x%08lX)", rx.id);
      check(tx.sizeData == rx.sizeData, "looped back dlc matches (%d)", rx.sizeData);
      check(0 == memcmp(tx.data, rx.data, tx.sizeData), "looped back data matches");
      check(0 != (rx.flags & CANAL_IDFLAG_EXTENDED), "received frame is extended");
    }
    check(emulator.cntCanal > 0, "emulator received the CANAL frame");

    // Zero length frame round trip
    canalMsg txEmpty;
    memset(&txEmpty, 0, sizeof(txEmpty));
    txEmpty.id = 0x99;
    txEmpty.flags = CANAL_IDFLAG_EXTENDED;
    txEmpty.sizeData = 0;
    check(CANAL_ERROR_SUCCESS == obj.writeMsgBlocking(&txEmpty, 1000),
          "writeMsgBlocking succeeds for zero length frame");

    memset(&rx, 0, sizeof(rx));
    check(CANAL_ERROR_SUCCESS == obj.readMsgBlocking(&rx, 3000),
          "zero length frame is looped back");
    check(0 == rx.sizeData && 0x99 == (rx.id & 0x1fffffff),
          "zero length frame id/dlc are correct");

    // Queue several frames, verify dataAvailable + readMsg
    for (int i = 0; i < 3; i++) {
      canalMsg burst;
      memset(&burst, 0, sizeof(burst));
      burst.id = (unsigned long)(0x100 + i);
      burst.flags = CANAL_IDFLAG_EXTENDED;
      burst.sizeData = 1;
      burst.data[0] = (unsigned char)i;
      obj.writeMsg(&burst);
    }

    // Wait for the three loopbacks to arrive
    int waitloops = 0;
    while ((obj.dataAvailable() < 3) && (waitloops++ < 300)) {
      usleep(10000);
    }
    check(3 == obj.dataAvailable(), "dataAvailable reports 3 queued frames (got %d)",
          obj.dataAvailable());

    for (int i = 0; i < 3; i++) {
      memset(&rx, 0, sizeof(rx));
      check(CANAL_ERROR_SUCCESS == obj.readMsg(&rx), "readMsg drains frame %d", i);
      check((unsigned long)(0x100 + i) == (rx.id & 0x1fffffff),
            "frame %d received in FIFO order", i);
    }
    check(CANAL_ERROR_FIFO_EMPTY == obj.readMsg(&rx),
          "readMsg on drained queue -> FIFO_EMPTY");
    check(CANAL_ERROR_TIMEOUT == obj.readMsgBlocking(&rx, 100),
          "readMsgBlocking on empty queue times out");

    // Statistics
    canalStatistics stats;
    check(CANAL_ERROR_SUCCESS == obj.getStatistics(&stats), "getStatistics succeeds");
    check(stats.cntTransmitFrames >= 5, "statistics: cntTransmitFrames >= 5 (got %lu)",
          stats.cntTransmitFrames);
    check(stats.cntReceiveFrames >= 5, "statistics: cntReceiveFrames >= 5 (got %lu)",
          stats.cntReceiveFrames);

    // Close
    check(CANAL_ERROR_SUCCESS == obj.close(), "close succeeds");
    check(!obj.m_bOpen, "driver reports closed state");
    check(emulator.cntClose > 0, "emulator received CLOSE command");
    check(0 == emulator.cntCrcErrors, "no CRC errors seen by emulator");
  }

  {
    // Enabling the hardware timestamp must send a CONFIGURE frame
    CCan4VSCPObj obj;
    std::string config = std::string(pSlaveName) + ";0";
    const int cntConfigBefore = emulator.cntConfig;
    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(),
                                          CAN4VSCP_FLAG_ENABLE_STRICT | CAN4VSCP_FLAG_ENABLE_TIMESTAMP),
          "open with timestamp flag succeeds");
    check(emulator.cntConfig > cntConfigBefore, "timestamp enable is sent as a CONFIGURE frame");
    obj.close();
  }

#ifdef __linux__
  {
    // Baud rate switch: the adapter starts at 115200, is told to switch
    // to 460800 (code 4) and the driver follows after the ACK
    const int cntBaudBefore = emulator.cntBaudConfig;
    std::string config = std::string(pSlaveName) + ";4";

    CCan4VSCPObj obj;
    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
          "open with baud rate code 4 succeeds");
    check(emulator.cntBaudConfig == cntBaudBefore + 1, "baud rate CONFIGURE frame sent once");
    check(4 == emulator.lastBaudCode, "baud rate CONFIGURE carries code 4");
    check(2 == emulator.lastConfigSize, "CONFIGURE declares payload size 2 (code + value)");
    check(460800 == emulator.adapterBaud(), "emulated adapter runs at 460800");

    uint32_t hostBaud = 0;
    check(can4vscp_getSerialSpeed(obj.m_com.getFD(), &hostBaud) && (460800 == hostBaud),
          "host serial port runs at 460800 (got %u)", hostBaud);
    check(loopbackWorks(obj, 0x4600), "frames flow at 460800");
    obj.close();
  }

  {
    // Reopen without an adapter reset: the adapter is still at 460800
    const int cntBaudBefore = emulator.cntBaudConfig;
    std::string config = std::string(pSlaveName) + ";4";

    CCan4VSCPObj obj;
    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
          "reopen finds adapter already at the configured rate");
    check(emulator.cntBaudConfig == cntBaudBefore, "no baud rate CONFIGURE needed on reopen");
    check(loopbackWorks(obj, 0x4601), "frames flow after reopen");

    // Adapter power cycle: back at 115200. softOpen must recover.
    emulator.resetAdapter();
    check(CANAL_ERROR_SUCCESS == obj.softOpen(), "softOpen recovers after adapter reset");
    check(460800 == emulator.adapterBaud(), "adapter switched to 460800 again");
    check(loopbackWorks(obj, 0x4602), "frames flow after softOpen");
    obj.close();
  }

  {
    // Idle reopen (flag bit 6): after an adapter reset with nothing to
    // transmit, the transmit thread's inactivity check must bring the
    // link back up on its own
    emulator.resetAdapter();
    std::string config = std::string(pSlaveName) + ";4";

    CCan4VSCPObj obj;
    check(CANAL_ERROR_SUCCESS ==
            obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT | CAN4VSCP_FLAG_ENABLE_REOPEN),
          "open with reopen flag succeeds");
    check(loopbackWorks(obj, 0x4610), "frames flow before the adapter reset");

    const int cntBaudBefore = emulator.cntBaudConfig;
    emulator.resetAdapter();

    // Pretend the interface has been quiet for longer than the timeout
    // (same clock as the driver: milliseconds, wrapping at 32 bits)
    struct timeval tv;
    gettimeofday(&tv, NULL);
    const uint32_t nowMs = (uint32_t) (1000 * tv.tv_sec + tv.tv_usec / 1000);
    obj.m_activity       = nowMs - (SOFT_OPEN_TIMEOUT + 1000);

    int waitloops = 0;
    while ((emulator.cntBaudConfig == cntBaudBefore) && (waitloops++ < 500)) {
      usleep(10000);
    }
    check(emulator.cntBaudConfig > cntBaudBefore, "idle driver switched the reset adapter again");
    check(loopbackWorks(obj, 0x4611), "frames flow after idle reopen");
    obj.close();
  }

  // Leave the adapter as a fresh one for the tests below
  emulator.resetAdapter();
#endif

  {
    // UDP debug output to the target given in the configuration string
    uint16_t port = 0;
    const int sock = openUdpListener(0, &port);
    check(sock >= 0, "UDP listener created");
    if (sock >= 0) {
      std::string config = std::string(pSlaveName) + ";0;127.0.0.1:" + std::to_string(port);
      CCan4VSCPObj obj;
      check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
            "open with UDP debug target succeeds");
      std::string line;
      check(waitForDatagram(sock, "debug: [vscpl1drv-can4vscp]", &line, 2000),
            "debug line received over UDP");
      check(!line.empty() && ('\n' != line.back()), "UDP datagram is one line without newline");
      obj.close();
      ::close(sock);
    }
  }

  {
    // UDP debug output to an IPv6 target given as [address]:port
    uint16_t port = 0;
    const int sock = openUdp6Listener(&port);
    if (sock < 0) {
      printf("  [SKIP] no IPv6 loopback, IPv6 UDP target not tested\n");
    }
    else {
      std::string config = std::string(pSlaveName) + ";0;[::1]:" + std::to_string(port);
      CCan4VSCPObj obj;
      check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
            "open with IPv6 UDP debug target succeeds");
      std::string line;
      check(waitForDatagram(sock, "debug: [vscpl1drv-can4vscp]", &line, 2000),
            "debug line received over UDP on IPv6");
      obj.close();
      ::close(sock);
    }
  }

  {
    // Flag bit 30 sends to the default target 127.0.0.1:9999
    uint16_t port = 0;
    const int sock = openUdpListener(CAN4VSCP_UDP_DEBUG_DEFAULT_PORT, &port);
    if (sock < 0) {
      printf("  [SKIP] port %d busy, default UDP target not tested\n", CAN4VSCP_UDP_DEBUG_DEFAULT_PORT);
    }
    else {
      std::string config = std::string(pSlaveName) + ";0";
      CCan4VSCPObj obj;
      check(CANAL_ERROR_SUCCESS ==
              obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT | CAN4VSCP_FLAG_ENABLE_UDP_DEBUG),
            "open with UDP debug flag succeeds");
      std::string line;
      check(waitForDatagram(sock, "debug: [vscpl1drv-can4vscp]", &line, 2000),
            "flag bit 30 sends debug lines to 127.0.0.1:9999");
      obj.close();
      ::close(sock);
    }
  }

  emulator.stop();
  ::close(fdMaster);
}

static void
testTruncatedCaps()
{
  section("Truncated capabilities reply on emulated adapter (pty)");

  const int fdMaster = posix_openpt(O_RDWR | O_NOCTTY);
  if ((fdMaster < 0) || (0 != grantpt(fdMaster)) || (0 != unlockpt(fdMaster))) {
    check(false, "unable to create pty pair");
    return;
  }

  const char *pSlaveName = ptsname(fdMaster);
  if (NULL == pSlaveName) {
    check(false, "unable to get pty slave name");
    ::close(fdMaster);
    return;
  }

  AdapterEmulator emulator(fdMaster);
  emulator.capsTruncated = true;
  emulator.start();

  {
    CCan4VSCPObj obj;
    std::string config = std::string(pSlaveName) + ";0";

    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), 0), "open succeeds without a usable capabilities reply");
    check(emulator.cntCaps > 0, "emulator received capabilities request");
    check(1 == obj.m_caps.maxVscpFrames, "truncated reply ignored: maxVscpFrames keeps default 1");
    check(1 == obj.m_caps.maxCanalFrames, "truncated reply ignored: maxCanalFrames keeps default 1");
    obj.close();
  }

  emulator.stop();
  ::close(fdMaster);
}

static void
testEmptyConfigReply()
{
  section("CONFIGURE answered without payload, as by the Frankfurt RS-232 (pty)");

  const int fdMaster = posix_openpt(O_RDWR | O_NOCTTY);
  if ((fdMaster < 0) || (0 != grantpt(fdMaster)) || (0 != unlockpt(fdMaster))) {
    check(false, "unable to create pty pair");
    return;
  }

  const char *pSlaveName = ptsname(fdMaster);
  if (NULL == pSlaveName) {
    check(false, "unable to get pty slave name");
    ::close(fdMaster);
    return;
  }

  AdapterEmulator emulator(fdMaster);
  emulator.emptyConfigReply = true;
  emulator.start();

  {
    CCan4VSCPObj obj;
    std::string config = std::string(pSlaveName) + ";0";
    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(),
                                          CAN4VSCP_FLAG_ENABLE_STRICT | CAN4VSCP_FLAG_ENABLE_TIMESTAMP),
          "empty ACK: timestamp enabled in strict mode");
    obj.close();
  }

#ifdef __linux__
  {
    CCan4VSCPObj obj;
    std::string config = std::string(pSlaveName) + ";4";
    check(CANAL_ERROR_SUCCESS == obj.open(config.c_str(), CAN4VSCP_FLAG_ENABLE_STRICT),
          "empty ACK: open with baud rate code 4 succeeds");
    uint32_t hostBaud = 0;
    check(can4vscp_getSerialSpeed(obj.m_com.getFD(), &hostBaud) && (460800 == hostBaud),
          "empty ACK: host follows the adapter to 460800 (got %u)", hostBaud);
    check(loopbackWorks(obj, 0x4620), "empty ACK: frames flow at 460800");
    obj.close();
  }
  emulator.resetAdapter();
#endif

  {
    emulator.refuseConfig = true;
    CCan4VSCPObj obj;
    std::string config = std::string(pSlaveName) + ";0";
    check(CANAL_ERROR_SUCCESS != obj.open(config.c_str(),
                                          CAN4VSCP_FLAG_ENABLE_STRICT | CAN4VSCP_FLAG_ENABLE_TIMESTAMP),
          "empty NACK: refused timestamp fails open in strict mode");
    obj.close();
  }

  emulator.stop();
  ::close(fdMaster);
}

static void
testLogAndBaudHelpers()
{
  section("Log level and baud rate helpers");

  check(spdlog::level::debug == can4vscp_parseLogLevel("DEBUG", spdlog::level::info),
        "log level names are case insensitive");
  check(spdlog::level::warn == can4vscp_parseLogLevel("warning", spdlog::level::info),
        "\"warning\" is warn");
  check(spdlog::level::off == can4vscp_parseLogLevel("off", spdlog::level::info), "\"off\" is off");
  check(spdlog::level::info == can4vscp_parseLogLevel("", spdlog::level::info),
        "empty level gives the default");
  check(spdlog::level::err == can4vscp_parseLogLevel("nonsense", spdlog::level::err),
        "unknown level gives the default");

  check(115200 == vscp_can4vscp_baudrate_from_code(VSCP_CAN4VSCP_BAUDRATE_115200), "code 0 is 115200 baud");
  check(625000 == vscp_can4vscp_baudrate_from_code(VSCP_CAN4VSCP_BAUDRATE_625000), "code 6 is 625000 baud");
  check(57600 == vscp_can4vscp_baudrate_from_code(VSCP_CAN4VSCP_BAUDRATE_57600), "code 12 is 57600 baud");
  check(0 == vscp_can4vscp_baudrate_from_code(VSCP_CAN4VSCP_BAUDRATE_MAX), "code 13 is invalid");
}

// ---------------------------------------------------------------------------
// Live stream mode: open a real serial device and dump received frames
// ---------------------------------------------------------------------------

static volatile sig_atomic_t gAbort = 0;

static void
sigHandler(int sig)
{
  gAbort = 1;
  // A second Ctrl+C terminates immediately
  signal(sig, SIG_DFL);
}

static int
liveStream(const char *pConfig, unsigned long flags, long maxFrames)
{
  printf("Live stream mode\n");
  printf("  config : %s\n", pConfig);
  printf("  flags  : 0x%08lX\n", flags);
  printf("Press Ctrl+C to stop (twice to force quit).\n\n");

  // No SA_RESTART: blocking calls must return with EINTR on Ctrl+C
  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = sigHandler;
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);

  CCan4VSCPObj obj;

  const int rv = obj.open(pConfig, flags);
  if (CANAL_ERROR_SUCCESS != rv) {
    fprintf(stderr, "Failed to open device [%s] rv=%d\n", pConfig, rv);
    return EXIT_FAILURE;
  }
  printf("Device open.\n\n");

  long cntFrames = 0;
  while (!gAbort && ((maxFrames <= 0) || (cntFrames < maxFrames))) {

    canalMsg msg;
    memset(&msg, 0, sizeof(msg));

    const int rvRead = obj.readMsgBlocking(&msg, 500);
    if ((CANAL_ERROR_TIMEOUT == rvRead) || (CANAL_ERROR_FIFO_EMPTY == rvRead)) {
      continue; // FIFO_EMPTY also happens when the wait is interrupted by Ctrl+C
    }
    if (CANAL_ERROR_SUCCESS != rvRead) {
      fprintf(stderr, "readMsgBlocking failed rv=%d\n", rvRead);
      break;
    }

    cntFrames++;
    printf("%6ld  ts=%10lu  id=0x%08lX  %s%sdlc=%u  data=[",
           cntFrames,
           msg.timestamp,
           msg.id & 0x1fffffff,
           (msg.flags & CANAL_IDFLAG_EXTENDED) ? "ext " : "",
           (msg.flags & CANAL_IDFLAG_RTR) ? "rtr " : "",
           msg.sizeData);
    for (unsigned i = 0; i < msg.sizeData; i++) {
      printf("%s%02X", i ? " " : "", msg.data[i]);
    }
    printf("]\n");
  }

  canalStatistics stats;
  if (CANAL_ERROR_SUCCESS == obj.getStatistics(&stats)) {
    printf("\nStatistics\n");
    printf("  received frames : %lu\n", stats.cntReceiveFrames);
    printf("  received bytes  : %lu\n", stats.cntReceiveData);
    printf("  overruns        : %lu\n", stats.cntOverruns);
  }

  obj.close();
  printf("Device closed.\n");

  return EXIT_SUCCESS;
}

// ---------------------------------------------------------------------------
// Driver information: the baud rate codes must be those the driver uses
// ---------------------------------------------------------------------------

static void
checkDriverInfo(const char *pName, const std::string &xml)
{
  check(0 == xml.compare(0, 5, "<?xml"), "%s: is plain XML", pName);

  const size_t posFlags = xml.find("<flags>");
  check(std::string::npos != posFlags, "%s: has flags", pName);

  // All choices before the flags are baud rates
  int cnt                  = 0;
  const std::string choice = "<choice value=\"";
  size_t pos               = 0;
  while ((std::string::npos != (pos = xml.find(choice, pos))) && (pos < posFlags)) {
    unsigned code = 0;
    unsigned baud = 0;
    const int n   = sscanf(xml.c_str() + pos, "<choice value=\"%u\" description = \"%u", &code, &baud);
    check((2 == n) && (baud == vscp_can4vscp_baudrate_from_code(code)), "%s: code %u is %u baud", pName, code, baud);
    cnt++;
    pos += choice.length();
  }
  check(VSCP_CAN4VSCP_BAUDRATE_MAX == cnt, "%s: lists all %d baud rates", pName, cnt);
}

static void
testDriverInfo(void)
{
  printf("\n== Driver information ==\n");
  checkDriverInfo("Linux", DRIVERINFO_LINUX);
  checkDriverInfo("Windows", DRIVERINFO_WINDOWS);
}

static void
usage(const char *pName)
{
  printf("Test application for the CAN4VSCP driver object (CCan4VSCPObj)\n\n");
  printf("Usage: %s [options]\n\n", pName);
  printf("Without options the self test (logic + pty adapter emulator) is run.\n\n");
  printf("Options:\n");
  printf("  --logic-only          Run only the pure logic tests (no pty)\n");
  printf("  --device <config>     Live stream mode: open a real device and dump\n");
  printf("                        received frames. Config is the driver string\n");
  printf("                        \"device[;baudcode[;udphost[:udpport][;loglevel]]]\"\n");
  printf("                        e.g. \"/dev/ttyUSB0;0\" (baud code 0 = 115200)\n");
  printf("  --flags <hex>         Driver open flags for --device (default 0)\n");
  printf("                          bit 0/1  mode: 0=normal 1=listen 2=loopback\n");
  printf("                          bit 2    no switch to CAN4VSCP mode\n");
  printf("                          bit 3    wait for ACK on sent frames\n");
  printf("                          bit 4    hardware timestamp\n");
  printf("                          bit 5    hardware handshake\n");
  printf("                          bit 6    enable reopen\n");
  printf("                          bit 7    strict mode (fail on any error)\n");
  printf("                          bit 30   UDP debug output (default 127.0.0.1:9999)\n");
  printf("                          bit 31   debug logging\n");
  printf("  --count <n>           Stop live stream after n frames (default: endless)\n");
  printf("  -h, --help            Show this help\n\n");
  printf("Examples:\n");
  printf("  %s\n", pName);
  printf("  %s --logic-only\n", pName);
  printf("  %s --device \"/dev/ttyUSB0;0\" --count 100\n", pName);
  printf("  %s --device \"/dev/ttyUSB0;0\" --flags 80\n", pName);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int
main(int argc, char *argv[])
{
  bool bSkipLive = false;
  const char *pDeviceConfig = NULL;
  unsigned long deviceFlags = 0;
  long maxFrames = 0;

  for (int i = 1; i < argc; i++) {
    if (0 == strcmp(argv[i], "--logic-only")) {
      bSkipLive = true;
    }
    else if ((0 == strcmp(argv[i], "--device")) && ((i + 1) < argc)) {
      pDeviceConfig = argv[++i];
    }
    else if ((0 == strcmp(argv[i], "--flags")) && ((i + 1) < argc)) {
      deviceFlags = strtoul(argv[++i], NULL, 16);
    }
    else if ((0 == strcmp(argv[i], "--count")) && ((i + 1) < argc)) {
      maxFrames = atol(argv[++i]);
    }
    else if ((0 == strcmp(argv[i], "--help")) || (0 == strcmp(argv[i], "-h"))) {
      usage(argv[0]);
      return EXIT_SUCCESS;
    }
    else {
      fprintf(stderr, "Unknown option: %s\n\n", argv[i]);
      usage(argv[0]);
      return EXIT_FAILURE;
    }
  }

  // The protocol CRC table must be initialized before use
  init_crc8();

  // Live stream mode: read from a real device instead of running tests
  if (NULL != pDeviceConfig) {
    return liveStream(pDeviceConfig, deviceFlags, maxFrames);
  }

  printf("CCan4VSCPObj test application\n");
  printf("=============================\n");

  testProtocolFraming();
  testFilterMask();
  testErrorPaths();
  testReceiveParsing();
  testLogAndBaudHelpers();
  testDriverInfo();

  if (!bSkipLive) {
    testLiveDriver();
    testTruncatedCaps();
    testEmptyConfigReply();
  }

  printf("\n----------------------------------------\n");
  printf("%d tests, %d failed\n", gTestCount, gFailCount);

  return gFailCount ? EXIT_FAILURE : EXIT_SUCCESS;
}
