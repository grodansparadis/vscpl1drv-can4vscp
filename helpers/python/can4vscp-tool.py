#!/usr/bin/env python3
# FILE: can4vscp-tool.py
#
# This file is part of the VSCP (https://www.vscp.org)
#
# The MIT License (MIT)
#
# Copyright (C) 2000-2026 Ake Hedman and contributors, [the VSCP project](https://www.vscp.org)
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

"""Talk to a CAN4VSCP adapter (VSCP serial protocol) from the command line.

Examples:
  can4vscp-tool.py noop                       is the adapter there?
  can4vscp-tool.py -p /dev/ttyUSB1 caps       ask for its capabilities
  can4vscp-tool.py selftest                   check the adapter, nothing on the bus
  can4vscp-tool.py selftest --loopback        ... and the CAN id, in loopback mode
  can4vscp-tool.py open                       start CAN traffic (normal mode)
  can4vscp-tool.py open --listen              listen only
  can4vscp-tool.py monitor                    show frames until Ctrl+C
  can4vscp-tool.py monitor -d 10              ... for 10 seconds
  can4vscp-tool.py send 0x123 1 2 3           send a CAN frame (extended id)
  can4vscp-tool.py close                      stop CAN traffic
  can4vscp-tool.py baud 460800                switch the link speed
  can4vscp-tool.py mode 1                     text (verbose) mode -> VSCP driver mode
  can4vscp-tool.py ports                      list serial ports

The port can also be set with the CAN4VSCP_PORT environment variable.
Exit status: 0 = OK, 1 = no or negative answer, 2 = usage or port error.
"""

import argparse
import os
import re
import sys
import time

DLE, STX, ETX = 0x10, 0x02, 0x03

FRAME_NAMES = {
    0: "NOOP", 1: "VSCP_EVENT", 2: "CANAL", 3: "CONFIGURE", 4: "POLL",
    5: "NO_EVENT", 6: "MULTI_FRAME_CANAL", 7: "MULTI_FRAME_VSCP",
    8: "CAPS_REQUEST", 9: "CAPS_RESPONSE", 10: "VSCP_EVENT_TIMESTAMP",
    11: "CANAL_TIMESTAMP", 12: "MULTI_FRAME_CANAL_TIMESTAMP",
    13: "MULTI_FRAME_VSCP_TIMESTAMP", 249: "SENT_ACK", 250: "SENT_NACK",
    251: "ACK", 252: "NACK", 253: "ERROR", 254: "COMMAND_REPLY", 255: "COMMAND",
}
FT_NOOP, FT_CANAL, FT_CONFIGURE, FT_CAPS_REQUEST, FT_CAPS_RESPONSE = 0, 2, 3, 8, 9
FT_ACK, FT_NACK, FT_ERROR, FT_COMMAND_REPLY, FT_COMMAND = 251, 252, 253, 254, 255
ERROR_NAMES = {1: "checksum error", 2: "unknown operation"}
CANAL_TYPES = {2: False, 6: False, 11: True, 12: True}  # type -> timestamped

COMMANDS = {"noop": 0, "open": 1, "listen": 2, "loopback": 3, "close": 4}
CONFIG_MODE, CONFIG_TIMESTAMP, CONFIG_BAUDRATE = 1, 2, 3
MODE_VSCP_DRIVER = 1  # Working mode that uses this protocol (0 is text mode)

# Baud rate codes of the adapter (SET_BAUDRATE_...)
BAUD_CODES = [115200, 128000, 230400, 256000, 460800, 500000, 625000,
              921600, 1000000, 9600, 19200, 38400, 57600]


def crc8(data):
    """CRC-8, polynomial 0x07, initial value 0 (same as the driver)."""
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def build_frame(ftype, seq, payload=b"", channel=0, declared=None):
    """Build a DLE/STX ... DLE/ETX frame with DLE stuffing and CRC."""
    size = len(payload) if declared is None else declared
    body = bytes([ftype, channel, seq & 0xFF, (size >> 8) & 0xFF, size & 0xFF]) + bytes(payload)
    out = bytearray([DLE, STX])
    for b in body + bytes([crc8(body)]):
        out += bytes([DLE, DLE]) if b == DLE else bytes([b])
    out += bytes([DLE, ETX])
    return bytes(out)


class FrameParser:
    """Collect bytes and return complete frames as (body, crc_ok)."""

    def __init__(self):
        self.buf = None
        self.dle = False

    def feed(self, data):
        frames = []
        for b in data:
            if self.dle:
                self.dle = False
                if b == STX:
                    self.buf = bytearray()
                elif b == ETX and self.buf is not None:
                    if len(self.buf) >= 6:
                        body, crc = bytes(self.buf[:-1]), self.buf[-1]
                        frames.append((body, crc8(body) == crc))
                    self.buf = None
                elif b == DLE and self.buf is not None:
                    self.buf.append(DLE)
                else:
                    self.buf = None  # Broken framing, wait for the next start
            elif b == DLE:
                self.dle = True
            elif self.buf is not None:
                self.buf.append(b)
        return frames


def describe(body, crc_ok):
    """One readable line for a received frame."""
    ftype, chan, seq = body[0], body[1], body[2]
    declared = (body[3] << 8) | body[4]
    payload = body[5:5 + declared]
    name = FRAME_NAMES.get(ftype, "type %d" % ftype)
    head = "%-15s seq=%-3d" % (name, seq)
    if chan:
        head += " ch=%d" % chan
    if not crc_ok:
        return head + " CRC ERROR " + payload.hex(" ")
    if ftype == FT_ERROR and len(payload) >= 1:
        return head + " adapter reports: %s" % ERROR_NAMES.get(payload[0], "error code %d" % payload[0])
    if ftype in CANAL_TYPES:
        frames = canal_frames(payload, CANAL_TYPES[ftype])
        if len(frames) == 1:
            return head + " " + frames[0]
        return head.rstrip() + "".join("\n    " + f for f in frames)
    if ftype == FT_CAPS_RESPONSE and len(payload) >= 4:
        return head + " max VSCP frames %d, max CANAL frames %d" % (
            (payload[0] << 8) | payload[1], (payload[2] << 8) | payload[3])
    if ftype == FT_CAPS_RESPONSE and len(payload) == 2:
        # Frankfurt RS-232 firmware: {max VSCP frames, 0}, no CANAL count
        return head + " max VSCP frames %d (2 byte reply %s, no CANAL frame count)" % (
            payload[0], payload.hex(" "))
    if ftype in (FT_COMMAND_REPLY, FT_ACK, FT_NACK) and len(payload) == 2:
        what = {v: k for k, v in COMMANDS.items()}.get(payload[1], payload[1])
        status = "OK" if payload[0] == 0 else "error %d" % payload[0]
        return head + " %s (%s)" % (status, what if ftype == FT_COMMAND_REPLY else "code %d" % payload[1])
    return head + (" " + payload.hex(" ") if payload else "")


def parse_canal(payload, timestamped):
    """Parse id(4) [timestamp(4)] dlc(1) data(dlc) records into a list of
    (id, timestamp or None, data); a malformed rest ends the list as
    (None, None, rest)."""
    out, pos, hdr = [], 0, 9 if timestamped else 5
    while pos + hdr <= len(payload):
        rec = payload[pos:]
        dlc = rec[hdr - 1]
        if dlc > 8 or pos + hdr + dlc > len(payload):
            out.append((None, None, bytes(rec)))
            break
        can_id = int.from_bytes(rec[0:4], "big") & 0x1FFFFFFF
        ts = int.from_bytes(rec[4:8], "big") if timestamped else None
        out.append((can_id, ts, bytes(rec[hdr:hdr + dlc])))
        pos += hdr + dlc
    return out


def canal_frames(payload, timestamped):
    """One text per CAN frame in the payload."""
    out = []
    for can_id, ts, data in parse_canal(payload, timestamped):
        if can_id is None:
            out.append("malformed: " + data.hex(" "))
            continue
        text = "id=0x%08X dlc=%d" % (can_id, len(data))
        if ts is not None:
            text += " ts=%dus" % ts
        if data:
            text += " data=" + data.hex(" ")
        vscp = vscp_describe(can_id, data) if VSCP_DECODE else None
        out.append("%s  [%s]" % (vscp, text) if vscp else text)
    return out or ["(empty)"]


# ---------------------------------------------------------------------------
# VSCP Level I over CAN: id bits 26-28 priority, 25 hard coded, 16-24 class,
# 8-15 type, 0-7 nickname of the sender. Names come from vscp_names.py.

VSCP_DECODE = True


def _load_names():
    import importlib.util
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "vscp_names.py")
    if not os.path.exists(path):
        return None
    spec = importlib.util.spec_from_file_location("vscp_names", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


NAMES = _load_names()

# Measurement data coding, bits 5-7 of the first data byte
CODING_BITS, CODING_BYTES, CODING_STRING, CODING_INT, CODING_NORM, CODING_FLOAT = range(6)


def vscp_fields(can_id):
    """(priority, hard coded, class, type, nickname) of a VSCP CAN id."""
    return ((can_id >> 26) & 7, bool(can_id & (1 << 25)), (can_id >> 16) & 0x1FF,
            (can_id >> 8) & 0xFF, can_id & 0xFF)


def vscp_event_name(vclass, vtype):
    if NAMES is None:
        return "class %d type %d" % (vclass, vtype)
    cname = NAMES.CLASSES.get(vclass, "class %d" % vclass)
    types = NAMES.TYPES.get(NAMES.TYPE_ALIASES.get(vclass, vclass), {})
    return "%s.%s" % (cname, types.get(vtype, "type %d" % vtype))


def measurement_value(coding, data, vtype, base_class):
    """Text for the value after a measurement data coding byte, or None."""
    fmt, unit, sensor = coding >> 5, (coding >> 3) & 3, coding & 7
    value = None
    if fmt == CODING_INT and data:
        value = str(int.from_bytes(data, "big", signed=True))
    elif fmt == CODING_NORM and len(data) >= 2:
        steps = data[0] & 0x7F
        raw = int.from_bytes(data[1:], "big", signed=True)
        if data[0] & 0x80:
            value = "%.*f" % (steps, raw / (10 ** steps))
        else:
            value = str(raw * (10 ** steps))
    elif fmt == CODING_FLOAT and len(data) == 4:
        import struct
        value = "%g" % struct.unpack(">f", data)[0]
    elif fmt == CODING_STRING:
        value = repr(data.decode("ascii", "replace"))
    elif fmt in (CODING_BITS, CODING_BYTES):
        value = data.hex(" ")
    if value is None:
        return None
    symbol = ""
    if NAMES is not None and base_class == 10:
        symbol = NAMES.UNITS.get(vtype, {}).get(unit, "unit %d" % unit)
    else:
        symbol = "unit %d" % unit
    return "%s %s (sensor %d)" % (value, symbol, sensor)


def vscp_describe(can_id, data):
    """Readable VSCP event, e.g. 'MEASUREMENT.TEMPERATURE from 0x02 prio 3: 28.45 °C (sensor 0)'."""
    prio, hard, vclass, vtype, node = vscp_fields(can_id)
    text = "%s from 0x%02X prio %d" % (vscp_event_name(vclass, vtype), node, prio)
    if hard:
        text += " hard-coded"
    base = NAMES.TYPE_ALIASES.get(vclass, vclass) if NAMES is not None else vclass
    value = None
    if base in (10, 11, 12, 13, 14) and data and vclass < 60:
        value = measurement_value(data[0], data[1:], vtype, base)
    elif 65 <= vclass <= 69 and len(data) >= 4:
        # MEASUREZONE: index, zone, subzone, data coding, value
        value = measurement_value(data[3], data[4:], vtype, base)
        if value:
            value += " zone %d/%d" % (data[1], data[2])
    return text + (": " + value if value else "")


class PortError(Exception):
    pass


class Port:
    """Serial port: pyserial when it is installed, else termios (Linux/macOS)."""

    def __init__(self, name, baudrate):
        self.name = name
        self.ser = None
        self.fd = None
        try:
            import serial  # https://pyserial.readthedocs.io
        except ImportError:
            serial = None
        if serial is not None:
            try:
                self.ser = serial.Serial(name, baudrate, timeout=0)
            except (serial.SerialException, ValueError) as e:
                raise PortError(port_hint(name, e))
            return
        if os.name == "nt":
            raise PortError("pyserial is needed on Windows: pip install pyserial")
        self._open_termios(name, baudrate)

    def _open_termios(self, name, baudrate):
        import termios
        try:
            self.fd = os.open(name, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        except OSError as e:
            raise PortError(port_hint(name, e))
        try:
            self.set_baudrate(baudrate)
        except (termios.error, OSError) as e:
            os.close(self.fd)
            self.fd = None
            raise PortError("%s is not a serial port (%s)" % (name, e))
        except PortError:
            os.close(self.fd)
            self.fd = None
            raise

    def supports(self, baudrate):
        """True if this port can be set to baudrate."""
        if self.ser is not None:
            return True
        import termios
        return hasattr(termios, "B%d" % baudrate)

    def set_baudrate(self, baudrate):
        if self.ser is not None:
            self.ser.baudrate = baudrate
            return
        import termios
        speed = getattr(termios, "B%d" % baudrate, None)
        if speed is None:
            raise PortError("%d baud needs pyserial: pip install pyserial" % baudrate)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = 0                                                     # iflag: raw
        attrs[1] = 0                                                     # oflag: raw
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL          # cflag: 8N1
        attrs[3] = 0                                                     # lflag: raw
        attrs[4] = attrs[5] = speed
        attrs[6][termios.VMIN] = 0
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)

    def write(self, data):
        if self.ser is not None:
            self.ser.write(data)
            self.ser.flush()
        else:
            os.write(self.fd, data)
            import termios
            termios.tcdrain(self.fd)

    def read(self, timeout):
        """Return what arrives within timeout seconds (may be empty)."""
        if self.ser is not None:
            self.ser.timeout = timeout
            return self.ser.read(self.ser.in_waiting or 1)
        import select
        ready, _, _ = select.select([self.fd], [], [], timeout)
        if not ready:
            return b""
        try:
            data = os.read(self.fd, 512)
        except BlockingIOError:
            return b""
        except OSError as e:
            raise PortError("%s: %s (device unplugged?)" % (self.name, e))
        if not data:
            raise PortError("%s was closed (device unplugged?)" % self.name)
        return data

    def close(self):
        if self.ser is not None:
            self.ser.close()
        elif self.fd is not None:
            os.close(self.fd)


def port_hint(name, err):
    text = "cannot open %s: %s" % (name, err)
    if "ermission" in str(err) and sys.platform.startswith("linux"):
        text += "\n  Add yourself to the dialout group: sudo usermod -aG dialout $USER (then log in again)"
    elif "No such file" in str(err) or "could not open" in str(err):
        text += "\n  List the serial ports with: can4vscp-tool.py ports"
    return text


class Adapter:
    def __init__(self, port, verbose):
        self.port = port
        self.verbose = verbose
        self.parser = FrameParser()
        self.seq = int(time.time()) & 0xFF
        self.last_seq = None
        # The Frankfurt RS-232 adapter does not answer the first frame after
        # it is powered up, so the first request is retried once
        self.first_request = True

    def send(self, ftype, payload=b"", declared=None):
        seq = self.seq
        self.seq = (self.seq + 1) & 0xFF
        self.last_seq = seq
        frame = build_frame(ftype, seq, payload, declared=declared)
        if self.verbose:
            print("-> " + frame.hex(" "))
        self.port.write(frame)
        return seq

    def frames(self, timeout):
        """Yield (body, crc_ok) for frames arriving within timeout seconds."""
        end = time.monotonic() + timeout
        while True:
            left = end - time.monotonic()
            if left <= 0:
                return
            data = self.port.read(min(left, 0.1))
            if data and self.verbose:
                print("<- " + data.hex(" "))
            for body, ok in self.parser.feed(data):
                # The adapter checks the link with NOOP frames; answer
                # them like the driver does
                if ok and body[0] == FT_NOOP:
                    self.port.write(build_frame(FT_ACK, body[2]))
                yield body, ok

    def request(self, ftype, payload, reply_types, timeout, declared=None, any_seq=False):
        """Send a frame and return the reply body with the same sequence number
        (any sequence number with any_seq). The first command, configuration
        or capabilities request is sent again once if it gets no answer; CAN
        frames are never sent twice."""
        retry = self.first_request and ftype in (FT_COMMAND, FT_CONFIGURE, FT_CAPS_REQUEST)
        self.first_request = False
        if retry:
            body = self._request_once(ftype, payload, reply_types, min(timeout, 0.5), declared, any_seq)
            if body is not None:
                return body
            if self.verbose:
                print("   no answer, sending again (the adapter misses the first frame after power up)")
        return self._request_once(ftype, payload, reply_types, timeout, declared, any_seq)

    def _request_once(self, ftype, payload, reply_types, timeout, declared, any_seq):
        seq = self.send(ftype, payload, declared)
        for body, ok in self.frames(timeout):
            if ok and (any_seq or body[2] == seq) and body[0] in reply_types:
                return body
            if self.verbose or not ok:
                print("   (other frame) " + describe(body, ok))
        return None


    def text_command(self, text, timeout=0.5):
        """Send a text (verbose) mode command and return the answer as text.
        Commands end with CR only: the firmware takes a LF as the first
        character of the next command."""
        if self.verbose:
            print("-> %r" % (text + "\r"))
        self.port.write(text.encode("ascii") + b"\r")
        answer = b""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            answer += self.port.read(0.05)
            if re.search(rb"(\+OK|-ERROR)[^\r\n]*\r\n", answer):
                break
        if self.verbose and answer:
            print("<- %r" % answer)
        return answer.decode("ascii", "replace")

    def text_mode_version(self):
        """Firmware version if the adapter is in text (verbose) mode, else
        None. Only asks for the version, nothing is changed."""
        self.text_command("")  # Ends what the binary frames left in its buffer
        m = re.search(r"Version:\s*(\S+)", self.text_command("VERSION"))
        return m.group(1) if m else None


def no_answer_hint(ad, hint="check port, baud rate and cable"):
    """Why a request got no answer: text mode if the adapter is in it, else hint."""
    version = ad.text_mode_version()
    if version is None:
        return hint
    return ("the adapter is in text (verbose) mode, firmware %s; "
            "switch it to VSCP driver mode with: can4vscp-tool.py -p %s mode %d" % (
                version, ad.port.name, MODE_VSCP_DRIVER))


def reply_status(body, code):
    """True for an OK reply {0, code}."""
    payload = body[5:5 + ((body[3] << 8) | body[4])]
    return body[0] in (FT_COMMAND_REPLY, FT_ACK) and payload == bytes([0, code])


def run_command(ad, name, timeout):
    code = COMMANDS[name]
    body = ad.request(FT_COMMAND, bytes([code]), (FT_COMMAND_REPLY,), timeout)
    if body is None:
        print("%s: no answer (%s)" % (name, no_answer_hint(ad)))
        return 1
    print(describe(body, True))
    return 0 if reply_status(body, code) else 1


def run_config(ad, code, value, timeout, label):
    body = ad.request(FT_CONFIGURE, bytes([code, value]), (FT_ACK, FT_NACK), timeout)
    if body is None:
        print("%s: no answer (%s)" % (label, no_answer_hint(ad)))
        return 1
    # The Frankfurt RS-232 firmware sends the ACK without a payload
    if reply_status(body, code) or (body[0] == FT_ACK and body[3:5] == b"\x00\x00"):
        print("%s: OK" % label)
        return 0
    print("%s: refused by the adapter (%s)" % (label, describe(body, True)))
    return 1


def cmd_mode(ad, value, timeout):
    """Set the working mode. VSCP driver mode can also be set from text mode,
    where the adapter only takes text commands."""
    if value == MODE_VSCP_DRIVER and ad.text_mode_version() is not None:
        answer = ad.text_command("SET MODE VSCP")
        if "+OK" not in answer:
            print("mode %d: refused by the adapter (%s)" % (value, answer.strip() or "no answer"))
            return 1
        print("mode %d: OK, switched from text mode to VSCP driver mode" % value)
        return 0
    return run_config(ad, CONFIG_MODE, value, timeout, "mode %d" % value)


def parse_baud(text):
    """Accept a baud rate (460800) or an adapter code (4)."""
    value = int(text, 0)
    if value in BAUD_CODES:
        return BAUD_CODES.index(value)
    if 0 <= value < len(BAUD_CODES):
        return value
    raise argparse.ArgumentTypeError(
        "unknown baud rate '%s'; use one of %s or a code 0-%d"
        % (text, ", ".join(str(b) for b in sorted(BAUD_CODES)), len(BAUD_CODES) - 1))


def parse_byte(text):
    value = int(text, 0)
    if not 0 <= value <= 255:
        raise argparse.ArgumentTypeError("'%s' is not a byte (0-255)" % text)
    return value


def parse_id(text):
    value = int(text, 0)
    if not 0 <= value <= 0x1FFFFFFF:
        raise argparse.ArgumentTypeError("'%s' is not a 29 bit CAN id" % text)
    return value


def cmd_ports(args):
    try:
        from serial.tools import list_ports
    except ImportError:
        import glob
        names = sorted(glob.glob("/dev/ttyUSB*") + glob.glob("/dev/ttyACM*") +
                       glob.glob("/dev/tty.usb*") + glob.glob("/dev/cu.usb*"))
        for n in names:
            print(n)
        if not names:
            print("No USB serial ports found.")
        return 0
    ports = list(list_ports.comports())
    if not args.all:
        # Built in serial ports without a device behind them say "n/a"
        hidden = [p for p in ports if p.description in ("n/a", "", None)]
        ports = [p for p in ports if p not in hidden]
    for p in sorted(ports, key=lambda p: p.device):
        print("%-20s %s" % (p.device, p.description))
    if not ports:
        print("No serial ports found.")
    if not args.all and hidden:
        print("(%d port(s) without a description hidden, --all shows them)" % len(hidden))
    return 0


# Test frame for selftest: bits set in all five bits 24-28 and in every byte,
# class 256 (Level II, ignored by Level I nodes) in case it reaches a bus
SELFTEST_ID = 0x1D00A55A
SELFTEST_DATA = bytes([0x01, 0x02, 0x10, 0x55, 0xAA, 0xFE, 0x7F, 0x80])


def quiet_command(ad, name, timeout):
    """Run a command, return True on an OK reply."""
    body = ad.request(FT_COMMAND, bytes([COMMANDS[name]]), (FT_COMMAND_REPLY,), timeout)
    return body is not None and reply_status(body, COMMANDS[name])


def echo_round_trip(ad, mode, timeout):
    """Put the adapter in mode, send the test frame and return
    (command ok, send answer, id of the echo or None)."""
    if not quiet_command(ad, mode, timeout):
        return False, None, None
    seq = ad.send(FT_CANAL, SELFTEST_ID.to_bytes(4, "big") + SELFTEST_DATA)
    answer, echo_id = None, None
    for body, ok in ad.frames(timeout):
        if not ok:
            continue
        if body[0] in (FT_ACK, FT_NACK) and body[2] == seq:
            answer = "ACK" if body[0] == FT_ACK else "NACK"
        if body[0] in CANAL_TYPES:
            payload = body[5:5 + ((body[3] << 8) | body[4])]
            for can_id, _ts, data in parse_canal(payload, CANAL_TYPES[body[0]]):
                if can_id is not None and data == SELFTEST_DATA:
                    echo_id = can_id
        if answer and echo_id is not None:
            break
    return True, answer, echo_id


def cmd_selftest(ad, args):
    """Check the adapter without putting anything on the bus."""
    results = []

    def report(status, name, detail):
        results.append(status)
        print("%-4s %-10s %s" % (status, name, detail))

    print("Self test of the adapter on %s at %d baud" % (ad.port.name, args.baud))
    try:
        if quiet_command(ad, "noop", args.timeout):
            report("PASS", "noop", "the adapter answers")
        else:
            report("FAIL", "noop", "no answer: " + no_answer_hint(ad, "check port, baud rate (-b) and cable"))
            return 1

        body = ad.request(FT_CAPS_REQUEST, bytes([1, 10]), (FT_CAPS_RESPONSE,), args.timeout, any_seq=True)
        seq = ad.last_seq
        if body is None:
            report("FAIL", "caps", "no capabilities reply")
        else:
            size = (body[3] << 8) | body[4]
            text = describe(body, True).split("seq=")[1].split(None, 1)[1]
            if body[2] != seq or size != 4:
                report("WARN", "caps", "%s; non standard reply (%s), the driver uses its defaults" % (
                    text, "own sequence number" if body[2] != seq else "size %d" % size))
            else:
                report("PASS", "caps", text)

        if not args.loopback:
            print("     (loopback test skipped: --loopback checks the CAN id and the LOOPBACK mode)")
        else:
            # Only the LOOPBACK command is used. Firmware before the fix in
            # can4vscp-frankfurt-rs232 (PR #12) swaps LISTEN and LOOPBACK, and
            # a frame sent in listen only mode stops the adapter answering.
            ok, answer, echo = echo_round_trip(ad, "loopback", args.timeout)
            if not ok:
                report("FAIL", "loopback", "LOOPBACK command refused")
            elif answer is None and echo is None:
                hung = not quiet_command(ad, "noop", args.timeout)
                if hung:
                    report("FAIL", "loopback", "the adapter stopped answering after the test frame. Its "
                           "firmware probably swaps LISTEN and LOOPBACK, so the frame was sent in listen "
                           "only mode. Power cycle the adapter and update its firmware.")
                    return summary(results)
                report("FAIL", "loopback", "no answer to the test frame")
            elif echo is None:
                report("FAIL", "loopback", "no echo of the test frame (send answered %s): LOOPBACK does not "
                       "give loopback mode" % answer)
            else:
                report("PASS", "loopback", "test frame echoed (send answered %s)" % answer)
                if echo == SELFTEST_ID:
                    report("PASS", "can-id", "id 0x%08X came back unchanged" % echo)
                else:
                    bits = [b for b in range(29) if (echo ^ SELFTEST_ID) >> b & 1]
                    report("FAIL", "can-id", "sent 0x%08X, came back 0x%08X: bits %s differ" % (
                        SELFTEST_ID, echo, ",".join(str(b) for b in bits)))
        if quiet_command(ad, "close", args.timeout):
            report("PASS", "close", "adapter closed")
        else:
            report("FAIL", "close", "CLOSE not answered")
    except KeyboardInterrupt:
        print()
    return summary(results)


def summary(results):
    failed = results.count("FAIL")
    print("%d passed, %d warning(s), %d failed" % (results.count("PASS"), results.count("WARN"), failed))
    return 1 if failed else 0


def cmd_monitor(ad, args):
    print("Showing frames from %s, Ctrl+C to stop." % ad.port.name)
    count = can_count = 0
    try:
        for body, ok in ad.frames(args.duration if args.duration else 1e9):
            stamp = time.strftime("%H:%M:%S")
            print("%s %s" % (stamp, describe(body, ok)))
            count += 1
            if ok and body[0] in CANAL_TYPES:
                can_count += len(canal_frames(body[5:5 + ((body[3] << 8) | body[4])], CANAL_TYPES[body[0]]))
            # CAN frames from the adapter are not ACKed: the driver does not
            # do it, and the firmware answers an ACK with ERROR 2
    except KeyboardInterrupt:
        print()
    print("%d CAN frame(s) in %d serial frame(s)" % (can_count, count))
    return 0


def main(argv=None):
    default_port = os.environ.get("CAN4VSCP_PORT", "COM1" if os.name == "nt" else "/dev/ttyUSB0")
    ap = argparse.ArgumentParser(
        prog="can4vscp-tool.py",
        description=__doc__.split("\n")[0],
        epilog="\n".join(__doc__.split("\n")[2:]),
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-p", "--port", default=default_port,
                    help="serial port (default %(default)s)")
    ap.add_argument("-b", "--baud", type=int, default=115200,
                    help="current link speed (default %(default)s, the adapter's start speed)")
    ap.add_argument("-t", "--timeout", type=float, default=1.0,
                    help="seconds to wait for an answer (default %(default)s)")
    ap.add_argument("-v", "--verbose", action="store_true", help="also show the raw bytes")
    ap.add_argument("--no-vscp", action="store_true",
                    help="show CAN frames as plain CAN, without VSCP event decoding")
    sub = ap.add_subparsers(dest="cmd", metavar="command")
    sub.required = True

    p = sub.add_parser("ports", help="list serial ports")
    p.add_argument("--all", action="store_true", help="also ports without a description")
    sub.add_parser("noop", help="check that the adapter answers")
    sub.add_parser("caps", help="show the adapter's capabilities")
    p = sub.add_parser("selftest", help="check the adapter and firmware (nothing is sent on the bus)")
    p.add_argument("--loopback", action="store_true",
                   help="also send a test frame in loopback mode to check the CAN id (firmware with "
                        "swapped LISTEN/LOOPBACK stops answering and needs a power cycle)")
    p = sub.add_parser("open", help="start CAN traffic")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--listen", action="store_true", help="listen only, never send on the bus")
    g.add_argument("--loopback", action="store_true", help="loopback, nothing goes to the bus")
    sub.add_parser("close", help="stop CAN traffic")
    p = sub.add_parser("send", help="send a CAN frame (extended id)")
    p.add_argument("id", type=parse_id, help="CAN id, e.g. 0x123")
    p.add_argument("data", type=parse_byte, nargs="*", help="up to 8 data bytes, e.g. 1 0x22")
    p = sub.add_parser("monitor", help="show received frames")
    p.add_argument("-d", "--duration", type=float, default=0, help="stop after this many seconds")
    p = sub.add_parser("timestamp", help="turn adapter time stamps on or off")
    p.add_argument("state", choices=["on", "off"])
    p = sub.add_parser("baud", help="switch the link speed (the adapter forgets it on restart)")
    p.add_argument("rate", type=parse_baud, help="baud rate, e.g. 460800, or adapter code 0-12")
    p = sub.add_parser("mode", help="set the working mode (the adapter remembers it)")
    p.add_argument("value", type=parse_byte, help="0 = text (verbose), 1 = VSCP driver (also from text mode)")

    args = ap.parse_args(argv)
    global VSCP_DECODE
    VSCP_DECODE = not args.no_vscp
    if args.cmd == "ports":
        return cmd_ports(args)
    if args.cmd == "send" and len(args.data) > 8:
        ap.error("a CAN frame has at most 8 data bytes")

    try:
        port = Port(args.port, args.baud)
    except PortError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    ad = Adapter(port, args.verbose)
    try:
        if args.cmd in ("noop", "close"):
            return run_command(ad, args.cmd, args.timeout)
        if args.cmd == "open":
            return run_command(ad, "listen" if args.listen else "loopback" if args.loopback else "open",
                               args.timeout)
        if args.cmd == "caps":
            # The Frankfurt RS-232 firmware answers with its own sequence number
            body = ad.request(FT_CAPS_REQUEST, bytes([1, 10]), (FT_CAPS_RESPONSE,), args.timeout,
                              any_seq=True)
            if body is None:
                print("caps: no answer (%s)" % no_answer_hint(ad))
                return 1
            print(describe(body, True))
            return 0
        if args.cmd == "send":
            payload = args.id.to_bytes(4, "big") + bytes(args.data)
            body = ad.request(FT_CANAL, payload, (FT_ACK, FT_NACK), args.timeout)
            if body is None:
                print("send: no answer (%s)" % no_answer_hint(ad, "is the adapter open? try: open"))
                return 1
            print("send: %s" % ("OK" if body[0] == FT_ACK else "NACK, frame not sent"))
            return 0 if body[0] == FT_ACK else 1
        if args.cmd == "monitor":
            return cmd_monitor(ad, args)
        if args.cmd == "selftest":
            return cmd_selftest(ad, args)
        if args.cmd == "timestamp":
            return run_config(ad, CONFIG_TIMESTAMP, 1 if args.state == "on" else 0, args.timeout,
                              "timestamp " + args.state)
        if args.cmd == "mode":
            return cmd_mode(ad, args.value, args.timeout)
        if args.cmd == "baud":
            rate = BAUD_CODES[args.rate]
            # Check first: once the adapter has switched, the port must follow
            if not port.supports(rate):
                print("error: this computer cannot set %d baud without pyserial: pip install pyserial" % rate,
                      file=sys.stderr)
                return 2
            status = run_config(ad, CONFIG_BAUDRATE, args.rate, args.timeout, "switch to %d baud" % rate)
            if status != 0:
                return status
            # The adapter switches after its ACK; follow it and check the link
            time.sleep(0.02)
            port.set_baudrate(rate)
            if run_command(ad, "noop", args.timeout) != 0:
                print("The adapter does not answer at %d baud." % rate)
                return 1
            print("Link now runs at %d baud. Use -b %d for the next commands." % (rate, rate))
            return 0
    except PortError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    except OSError as e:
        print("error: %s: %s" % (args.port, e), file=sys.stderr)
        return 2
    finally:
        port.close()
    return 2


if __name__ == "__main__":
    sys.exit(main())
