#!/usr/bin/env python3
#
# Test helpers/python/can4vscp-tool.py against an emulated adapter on a
# pseudo terminal. Linux and macOS, standard library only.
#
# Usage: python3 tests/test-can4vscp-tool.py
#

import importlib.util
import os
import pty
import subprocess  # nosec B404 - runs the tool under test
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "helpers", "python", "can4vscp-tool.py")

spec = importlib.util.spec_from_file_location("tool", TOOL)
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

failures = 0
count = 0


def check(cond, text):
    global failures, count
    count += 1
    if not cond:
        failures += 1
    print("  [%s] %s" % ("PASS" if cond else "FAIL", text))


class Emulator(threading.Thread):
    """Answers like the adapter firmware. CAN frames to send can be queued."""

    def __init__(self, fd, canal_ack=True, frankfurt_caps=False, swap_modes=False, id_bug=False,
                 miss_first=False, text_mode=False, empty_ack=False):
        super().__init__(daemon=True)
        # Like the real adapter after power up: the first frame gets no answer
        self.miss_first = miss_first
        # Frankfurt RS-232 firmware: ACK/NACK to CONFIGURE without a payload
        self.empty_ack = empty_ack
        # Text (verbose) mode: commands end with CR, frames are not understood
        self.text_mode = text_mode
        self.text_buf = b""
        self.text_commands = []
        self.frankfurt_caps = frankfurt_caps
        # Frankfurt RS-232 firmware bugs: swapped LISTEN/LOOPBACK, id byte 0 << 26.
        # Like the real adapter, a frame sent in listen only mode hangs it.
        self.swap_modes = swap_modes
        self.id_bug = id_bug
        self.hung = False
        self.can_mode = "closed"
        self.own_seq = 0
        self.fd = fd
        self.canal_ack = canal_ack
        self.parser = tool.FrameParser()
        self.received = []
        self.outgoing = []
        self.stop = False

    def reply(self, ftype, seq, payload=b""):
        os.write(self.fd, tool.build_frame(ftype, seq, payload))

    def feed_text(self, data):
        for b in data:
            if b != 0x0D:
                self.text_buf += bytes([b])
                continue
            cmd, self.text_buf = self.text_buf, b""
            self.text_commands.append(cmd)
            if cmd == b"VERSION":
                os.write(self.fd, b"Version: 1.2.0\r\n+OK\r\n")
            elif cmd == b"SET MODE VSCP":
                self.text_mode = False
                os.write(self.fd, b"+OK - Mode is now VSCP Driver\r\n")
            else:
                os.write(self.fd, b"-ERROR - Unknown command\r\n")

    def run(self):
        import select
        while not self.stop:
            for frame in self.outgoing:
                os.write(self.fd, frame)
            self.outgoing = []
            r, _, _ = select.select([self.fd], [], [], 0.05)
            if not r:
                continue
            try:
                data = os.read(self.fd, 512)
            except OSError:
                return
            if self.text_mode:
                self.feed_text(data)
                continue
            for body, ok in self.parser.feed(data):
                self.received.append((body, ok))
                if self.hung:
                    continue
                if self.miss_first:
                    self.miss_first = False
                    continue
                ftype, seq, payload = body[0], body[2], body[5:]
                if not ok:
                    self.reply(tool.FT_NACK, seq)
                elif ftype == tool.FT_COMMAND:
                    modes = {1: "normal", 2: "listen", 3: "loopback", 4: "closed"}
                    if self.swap_modes:
                        modes.update({2: "loopback", 3: "listen"})
                    self.can_mode = modes.get(payload[0], self.can_mode)
                    self.reply(tool.FT_COMMAND_REPLY, seq, bytes([0, payload[0]]))
                elif ftype == tool.FT_CONFIGURE:
                    ok_cfg = payload[0] != tool.CONFIG_BAUDRATE or payload[1] < len(tool.BAUD_CODES)
                    self.reply(tool.FT_ACK if ok_cfg else tool.FT_NACK, seq,
                               b"" if self.empty_ack else bytes([0, payload[0]]))
                elif ftype == tool.FT_CAPS_REQUEST and self.frankfurt_caps:
                    # As the firmware: own sequence counter, {max VSCP frames, 0}
                    self.reply(tool.FT_CAPS_RESPONSE, self.own_seq, bytes([1, 0]))
                    self.own_seq += 1
                elif ftype == tool.FT_CAPS_REQUEST:
                    self.reply(tool.FT_CAPS_RESPONSE, seq, bytes([0, 2, 0, 10]))
                elif ftype == tool.FT_CANAL and self.can_mode == "listen":
                    self.hung = True
                elif ftype == tool.FT_CANAL:
                    self.reply(tool.FT_ACK if self.canal_ack else tool.FT_NACK, seq)
                    if self.can_mode == "loopback":
                        can_id = int.from_bytes(payload[0:4], "big")
                        if self.id_bug:
                            can_id = ((payload[0] << 26) | (can_id & 0xFFFFFF)) & 0x1FFFFFFF
                        data = payload[4:]
                        echo = can_id.to_bytes(4, "big") + bytes([len(data)]) + data
                        self.reply(6, self.own_seq, echo)  # MULTI_FRAME_CANAL, as the firmware
                        self.own_seq += 1


def run(args, timeout=10):
    # The tool under test with fixed test arguments, no shell
    cmd = [sys.executable, TOOL] + args
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)  # nosec B603 # nosemgrep
    return p.returncode, p.stdout + p.stderr


def monitor_with(emu, base, frames, duration):
    """Run monitor and let the emulator send frames only once the port is
    open (pyserial empties the input buffer when it opens the port)."""
    cmd = [sys.executable, "-u", TOOL] + base + ["monitor", "-d", str(duration)]
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)  # nosec B603 # nosemgrep
    first = p.stdout.readline()  # "Showing frames from ..." comes after the port is open
    emu.outgoing.extend(frames)
    rest, _ = p.communicate(timeout=duration + 10)
    return p.returncode, first + rest


def with_adapter(canal_ack=True, frankfurt_caps=False, swap_modes=False, id_bug=False, miss_first=False,
                 text_mode=False, empty_ack=False):
    master, slave = pty.openpty()
    emu = Emulator(master, canal_ack, frankfurt_caps, swap_modes, id_bug, miss_first, text_mode, empty_ack)
    emu.start()
    return emu, os.ttyname(slave), slave


def main():
    print("Protocol helpers")
    # Value from the old commandClose.py comment: close frame CRC is 0xa6
    check(tool.crc8(bytes([0xFF, 0, 0, 0, 1, 4])) == 0xA6, "CRC-8 matches the known close frame")
    frame = tool.build_frame(2, 0x10, bytes([0x10, 1]))
    check(frame.count(bytes([0x10, 0x10])) == 2, "DLE in sequence and payload is doubled")
    frames = tool.FrameParser().feed(b"\x00\x99" + frame + frame[:5])
    check(len(frames) == 1 and frames[0][1] and frames[0][0][2] == 0x10 and frames[0][0][5:7] == b"\x10\x01",
          "parser skips noise, unstuffs and keeps a partial frame back")
    bad = bytearray(frame)
    bad[-3] ^= 0xFF
    check(tool.FrameParser().feed(bytes(bad))[0][1] is False, "parser reports a CRC error")
    check(tool.parse_baud("460800") == 4 and tool.parse_baud("4") == 4, "baud given as rate or code")
    rec = bytes([0, 0, 1, 0x23, 2, 0xAA, 0xBB])
    tool.VSCP_DECODE = False
    check(tool.canal_frames(rec, False) == ["id=0x00000123 dlc=2 data=aa bb"], "CANAL record decoded (plain CAN)")
    tool.VSCP_DECODE = True
    check(tool.canal_frames(rec, False) == ["PROTOCOL.SEGCTRL_HEARTBEAT from 0x23 prio 0  [id=0x00000123 dlc=2 data=aa bb]"],
          "CANAL record decoded (VSCP)")

    print("VSCP decoding (frames captured from a real bus)")
    d = tool.vscp_describe
    check(d(0x0C0A0602, bytes.fromhex("88820b1d")) == "MEASUREMENT.TEMPERATURE from 0x02 prio 3: 28.45 °C (sensor 0)",
          "temperature, normalized integer")
    check(d(0x0C0A0602, bytes.fromhex("8982fe8c")).endswith(": -3.72 °C (sensor 1)"), "negative temperature")
    check(d(0x1C140902, bytes.fromhex("0012ff")) == "INFORMATION.NODE_HEARTBEAT from 0x02 prio 7",
          "heartbeat name, sender and priority")
    check(d(0x0C0A0602, bytes([0xA8]) + b"\x41\xe4\x00\x00").endswith(": 28.5 °C (sensor 0)"), "float coding")
    check(d(0x0C0A0602, bytes([0x68, 0xFF, 0x9C])).endswith(": -100 °C (sensor 0)"), "integer coding")
    check(d(0x0C410602, bytes([7, 1, 2, 0x88, 0x81, 0x01, 0x00])).endswith(": 25.6 °C (sensor 0) zone 1/2"),
          "MEASUREZONE value with zone")
    check(d(0x02000001, b"") == "PROTOCOL.GENERAL from 0x01 prio 0 hard-coded", "hard-coded bit shown")
    check(tool.vscp_event_name(60, 6) == "MEASUREMENT64.TEMPERATURE", "aliased class uses the base class types")

    print("Command line")
    code, out = run(["--help"])
    check(code == 0 and "monitor" in out and "Exit status" in out, "--help lists commands and exit codes")
    code, out = run(["-p", "/dev/does-not-exist", "noop"])
    check(code == 2 and "cannot open /dev/does-not-exist" in out and "ports" in out,
          "missing port: exit 2 with a hint")
    code, out = run(["send", "0x123"] + ["1"] * 9)
    check(code == 2 and "at most 8" in out, "more than 8 data bytes refused")
    code, out = run(["baud", "12345"])
    check(code == 2 and "unknown baud rate" in out, "unknown baud rate refused with the valid list")

    print("Against the emulated adapter")
    emu, name, slave = with_adapter()
    base = ["-p", name, "-t", "2"]
    code, out = run(base + ["noop"])
    check(code == 0 and "COMMAND_REPLY" in out and "OK (noop)" in out, "noop answered")
    code, out = run(base + ["caps"])
    check(code == 0 and "max VSCP frames 2, max CANAL frames 10" in out, "caps decoded")
    code, out = run(base + ["open", "--listen"])
    check(code == 0 and "OK (listen)" in out, "open --listen sends LISTEN")
    code, out = run(base + ["open"])
    check(code == 0 and "OK (open)" in out and emu.can_mode == "normal", "open sends OPEN")
    code, out = run(base + ["send", "0x1234", "1", "0x10"])
    sent = [b for b, ok in emu.received if b[0] == tool.FT_CANAL]
    check(code == 0 and "send: OK" in out and sent and sent[-1][5:] == bytes([0, 0, 0x12, 0x34, 1, 0x10]),
          "send: id and data (with a DLE byte) arrive at the adapter")
    code, out = run(base + ["timestamp", "on"])
    cfg = [b for b, ok in emu.received if b[0] == tool.FT_CONFIGURE]
    check(code == 0 and cfg[-1][5:] == bytes([2, 1]), "timestamp on sends CONFIGURE 2,1")
    # 19200 has a termios constant on Linux and macOS
    code, out = run(base + ["baud", "19200"])
    cfg = [b for b, ok in emu.received if b[0] == tool.FT_CONFIGURE]
    check(code == 0 and cfg[-1][3:5] == b"\x00\x02" and cfg[-1][5:] == bytes([3, 10])
          and "now runs at 19200" in out, "baud switch: CONFIGURE size 2, code 10, link checked")
    try:
        import serial  # noqa: F401
        have_pyserial = True
    except ImportError:
        have_pyserial = False
    if not have_pyserial:
        before = len(emu.received)
        code, out = run(base + ["baud", "625000"])
        check(code == 2 and "pyserial" in out and len(emu.received) == before,
              "unsupported rate refused before the adapter is told to switch")

    before = len(emu.received)
    code, out = monitor_with(emu, base, [tool.build_frame(tool.FT_NOOP, 42)], 1)
    check(any(b[0] == tool.FT_ACK and b[2] == 42 for b, ok in emu.received[before:]),
          "NOOP from the adapter is ACKed")

    before = len(emu.received)
    code, out = monitor_with(emu, base, [tool.build_frame(tool.FT_CANAL, 7, bytes([0, 0, 0, 0x55, 1, 0x42])),
                                         tool.build_frame(11, 8, bytes([0, 0, 1, 0, 0, 0, 0, 99, 0]))], 1.5)
    acks = [b for b, ok in emu.received[before:] if b[0] == tool.FT_ACK]
    check(code == 0 and "id=0x00000055 dlc=1 data=42" in out and "ts=99us" in out and "2 CAN frame(s) in 2 serial frame(s)" in out,
          "monitor decodes CAN frames with and without timestamp")
    check(acks == [], "monitor does not ACK CAN frames (the firmware answers that with ERROR)")
    check(tool.describe(bytes([253, 0, 9, 0, 1, 2]), True).endswith("adapter reports: unknown operation"),
          "ERROR frame decoded")
    emu.stop = True

    emu, name, slave = with_adapter(frankfurt_caps=True)
    code, out = run(["-p", name, "-t", "2", "caps"])
    check(code == 0 and "max VSCP frames 1 (2 byte reply 01 00" in out,
          "caps: Frankfurt RS-232 reply (own sequence number, 2 bytes) decoded")
    emu.stop = True

    emu, name, slave = with_adapter()
    code, out = run(["-p", name, "-t", "1", "selftest"])
    check(code == 0 and "0 failed" in out and "loopback test skipped" in out
          and not any(b[0] == tool.FT_CANAL for b, ok in emu.received),
          "selftest without --loopback passes and sends no CAN frame")
    code, out = run(["-p", name, "-t", "1", "selftest", "--loopback"])
    check(code == 0 and "PASS loopback" in out and "came back unchanged" in out and "0 failed" in out,
          "selftest --loopback on a good adapter: echo with the same id")
    check(emu.can_mode == "closed", "selftest leaves the adapter closed")
    code, out = run(["-p", name, "-t", "2", "--no-vscp", "monitor", "-d", "0.3"])
    check(code == 0, "--no-vscp accepted")
    emu.stop = True

    emu, name, slave = with_adapter(id_bug=True)
    code, out = run(["-p", name, "-t", "1", "selftest", "--loopback"])
    check(code == 1 and "sent 0x1D00A55A, came back 0x1400A55A: bits 24,27 differ" in out,
          "selftest --loopback finds the id corruption and the bits")
    emu.stop = True

    emu, name, slave = with_adapter(frankfurt_caps=True, swap_modes=True, id_bug=True)
    code, out = run(["-p", name, "-t", "1", "selftest"])
    check(code == 0 and "WARN caps" in out and "own sequence number" in out and not emu.hung,
          "selftest on old firmware: caps warning, adapter not hung")
    code, out = run(["-p", name, "-t", "1", "selftest", "--loopback"])
    check(code == 1 and "stopped answering" in out and "Power cycle" in out,
          "selftest --loopback on old firmware explains the hang")
    check(not any(b[0] == tool.FT_COMMAND and b[5] == tool.COMMANDS["listen"] for b, ok in emu.received),
          "selftest never sends the LISTEN command")
    emu.stop = True

    emu, name, slave = with_adapter(miss_first=True)
    code, out = run(["-p", name, "-t", "2", "noop"])
    noops = [b for b, ok in emu.received if b[0] == tool.FT_COMMAND]
    check(code == 0 and "OK (noop)" in out and len(noops) == 2, "first command after power up is sent again once")
    emu.miss_first = True
    code, out = run(["-p", name, "-t", "2", "selftest"])
    check(code == 0 and "0 failed" in out, "selftest right after power up")
    emu.can_mode = "normal"
    emu.miss_first = True
    before = len(emu.received)
    code, out = run(["-p", name, "-t", "1", "send", "0x1"])
    sends = [b for b, ok in emu.received[before:] if b[0] == tool.FT_CANAL]
    check(code == 1 and len(sends) == 1, "a CAN frame is never sent twice")
    emu.stop = True

    emu, name, slave = with_adapter(empty_ack=True)
    for args in (["mode", "1"], ["timestamp", "on"], ["baud", "19200"]):
        code, out = run(["-p", name, "-t", "1"] + args)
        check(code == 0 and ": OK" in out, "%s: an ACK without payload (Frankfurt RS-232) is OK" % args[0])
    emu.stop = True

    emu, name, slave = with_adapter(text_mode=True)
    for args in (["noop"], ["caps"], ["send", "0x1"], ["timestamp", "on"], ["selftest", "--loopback"]):
        code, out = run(["-p", name, "-t", "0.5"] + args)
        check(code == 1 and "text (verbose) mode, firmware 1.2.0" in out and "-p %s mode 1" % name in out,
              "%s in text mode: says so and how to switch" % args[0])
    check(emu.text_mode and b"SET MODE VSCP" not in emu.text_commands, "the check does not change the mode")
    code, out = run(["-p", name, "-t", "0.5", "mode", "1"])
    check(code == 0 and "switched from text mode" in out and not emu.text_mode, "mode 1 leaves text mode")
    code, out = run(["-p", name, "-t", "1", "selftest", "--loopback"])
    check(code == 0 and "0 failed" in out, "selftest passes after mode 1")
    code, out = run(["-p", name, "-t", "1", "mode", "1"])
    cfg = [b for b, ok in emu.received if b[0] == tool.FT_CONFIGURE]
    check(code == 0 and cfg and cfg[-1][5:] == bytes([1, 1]), "mode 1 in VSCP driver mode sends CONFIGURE 1,1")
    emu.stop = True

    emu, name, slave = with_adapter(canal_ack=False)
    code, out = run(["-p", name, "-t", "2", "send", "0x1"])
    check(code == 1 and "NACK" in out, "NACK on send: exit 1")
    emu.stop = True

    if not have_pyserial:
        code, out = run(["-p", "/dev/null", "noop"])
        check(code == 2 and "not a serial port" in out and "Traceback" not in out,
              "non serial path: exit 2 without a traceback")

        # The device goes away while monitoring
        master, slave = pty.openpty()
        p = subprocess.Popen([sys.executable, TOOL, "-p", os.ttyname(slave), "monitor"],  # nosec B603 # nosemgrep
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(0.5)
        os.close(master)
        os.close(slave)
        try:
            out, _ = p.communicate(timeout=5)
            code = p.returncode
        except subprocess.TimeoutExpired:
            p.kill()
            out, code = "", None
        check(code == 2 and "unplugged" in out, "unplugged device ends monitor with exit 2")

    master, slave = pty.openpty()
    t0 = time.monotonic()
    code, out = run(["-p", os.ttyname(slave), "-t", "0.5", "noop"])
    check(code == 1 and "no answer (check port" in out and time.monotonic() - t0 < 5, "silent adapter: exit 1 after the timeout")

    print("%d tests, %d failed" % (count, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
