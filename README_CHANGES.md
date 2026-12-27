# Changes in vscpl1drv-can4vscp

Every change that goes into a release is listed here, newest release first.
Add each change under **Unreleased** when it is made. When a release is
tagged, rename **Unreleased** to the version and date, and start a new
**Unreleased** section above it.

## Unreleased

- vscp library b77097bc: VSCP event dates read from JSON and XML were one month late, and the legacy JSON key `vscpObId` is read
- Docs: install with apt from the VSCP apt repository, https://apt.vscp.org

## v26.12.45 - 2026-12-17

- Build against vscp master 895b7918f: the serial port is opened with O_NOCTTY, so unplugging the adapter no longer sends SIGHUP to the program that loaded the driver (it stopped the VSCP daemon)
- CanalBlockingSend and CanalBlockingReceive: a timeout of 0 waits forever, as CANAL specifies (it returned at once)
- Docs: an "Important on Linux" section: the user that runs the VSCP daemon (vscp) must be in the dialout group, and how to add it; the daemon configuration examples are JSON (they were the old XML)

## v26.12.38 - 2026-12-15

- Docs: PDF manual (no code changes)

## v26.12.37 - 2026-12-10

- Windows: the driver exports the CANAL functions. The packages of v26.09.85 and v26.12.11 exported none, so no program could use them
- Linux x64: the packages are built on Debian 12. Those of v26.12.11 needed glibc 2.42, which for example Debian 13 does not have
- CI loads the built driver on Windows and Linux x64 and checks its functions (`scripts/check-driver.py`)
- `CanalGetDriverInfo()` returns plain XML, as the CANAL specification says, instead of base64 that VSCP Works could not read
- Driver information: corrected the baud rate codes (230400 to 1000000 and 9600 had the wrong code) and loopback mode, and replaced dead help links. `src/common/driverinfo.h` is generated from the XML files, and a test checks the codes against the driver
- Replaced the dead links to the Frankfurt RS-232 product page in README.md
- New helper tool `helpers/python/can4vscp-tool.py` with `--help`: noop, caps, open/listen/loopback, close, send, monitor (decoded CAN frames), timestamp, baud switching and port listing. It stops after a timeout and returns an exit status, and needs no extra packages on Linux and macOS
- The old helper scripts run the new tool with their old arguments instead of looping forever; removed their compiled `.pyc` files from git
- Test for the helper tool against an emulated adapter (`ctest`)
- The helper tool shows CAN frames as VSCP events: class and type names, sender, priority, and measurement values with units (`--no-vscp` for plain CAN). Names are generated from the vscp headers by `helpers/python/gen-vscp-names.py`
- Helper tool: the first command after opening the port is sent again once if it gets no answer (the adapter misses the first frame after power up); CAN frames are never sent twice
- Helper tool `selftest`: checks that the adapter answers and its capabilities reply; `--loopback` also checks that a frame comes back with the same CAN id
- Helper tool: when the adapter does not answer, the tool checks if it is in text (verbose) mode, as after a firmware update that reset its settings, and says how to switch. `mode 1` now also works from text mode
- Helper tool: `mode`, `timestamp` and `baud` accept the ACK without payload that the Frankfurt RS-232 sends, instead of reporting "refused"
- Accept the ACK/NACK without payload that the Frankfurt RS-232 sends to a configuration request. Before, enabling time stamps was reported as failed (open failed in strict mode), and a baud rate switch was never accepted. Switching the baud rate of a Frankfurt RS-232 needs firmware 1.2.1 or later: 1.2.0 cuts off the end of the ACK when it changes rate
- The serial protocol code (framing, byte stuffing, CRC, frame decoding, CAN payload parsing) moved to `vscp-can4vscp-serial.cpp/.h` in the vscp repository (src/vscp/common); `src/common/can4vscp-protocol.*` is removed. The receiver now drops a frame with a bad escape sequence (a DLE followed by anything other than STX, ETX or DLE) instead of keeping the byte, and the capabilities reply is also read in the two byte form the Frankfurt RS-232 sends
- Replies from the adapter (capabilities, command replies, configure ACK/NACK) are only read as far as bytes were received. A reply whose header claims more bytes than it holds is ignored instead of read from uninitialised memory

## v26.12.11 - 2026-12-09

- Switch the serial link to the configured baud rate: the adapter is told to switch, the host port follows after the ACK, and the link is checked. A driver restart finds an adapter that is still at the configured rate, and soft reopen recovers an adapter that was restarted
- Set any serial speed on Linux (termios2) and macOS, also the non standard rates
- Fix reopen (flag bit 6) on an idle interface: the transmit thread skipped the inactivity check whenever its queue was empty
- Restore UDP debug output (flag bit 30 or udphost in the configuration string): one `level: message` datagram per log line, host names and IPv6 supported
- Debug logging with flag bit 31, and syslog output at the level given in the configuration string; the host program's loggers and syslog identity are left untouched
- Document the default baud rate code (0 = 115200) correctly
- Fix the Linux driver never opening its serial port (a closed port has fd -1, not 0)
- Use the device name / COM port from the configuration string instead of always /dev/ttyUSB0 / COM1
- Send baud rate and other configuration as CONFIGURE frames and wait for the configure ACK/NACK
- Fix the receive filter flag tests, multi frame receive (own id per frame, full 32 bit timestamps, bounded parsing) and the soft reopen time units
- Reject messages with more than 8 data bytes; fail open() cleanly if a worker thread cannot be created
- CANAL entry points return CANAL_ERROR_PARAMETER for an invalid handle; Linux CanalGetDriverInfo returns the driver info
- Flags documentation: bit 6 is reopen, bit 7 is strict mode
- Spelling fixes in code comments, log messages, README and man page
- CI: GitHub Actions moved off the deprecated Node 20 runtime
- Build against vscp master 6161b4765 (Comm::isOpen() fix)
- Build against the latest vscp master (d75d4f5c6)
- Fix the CI checksum step: readable SHA256SUMS files, bash 3.2 on macOS, and jobs that run in a subfolder
- Replace the third-party/vscp and third-party/spdlog git submodules with CMake FetchContent (same pinned commits)
- Add scripts/download-artifacts.sh to download and verify the newest CI build artifacts
- CI writes a SHA256SUMS-<artifact> checksum file into every uploaded build artifact

## v26.09.85 - 2026-09-22

- Fixed workflow (534c116)
- Testing (d0b2146)
- Added git install ti minimized image (f4fe26b)
- Testing build on bookworm (7348c44)
- Building with older glibc (9208377)
- Updated readme (3c48870)
- Fixed double define on Windows (fb6757e)
- Removed leftovers since EPIPE hook (71de0e1)
- Fixed order in CMake to make Windows happy (353dd56)
- Guarding against windows include order (cbef7f0)
- Removed sigpipe hook (4f7272e)
- Removed unused signal handling (ca55e93)
- Removed custom UDP debug (608590a)
- Debug flag removed. Now using debug level of host (b54dc24)
- Now using parent debug (fd52d60)
- Added errno to linux serial port open debug message (c2f4981)
- Using default debug channel instead of opening a new one (573fdbb)
- Added log flush (676d9d5)
- Debugging log setup (08f24d1)
- Added default UDP host (ca8ecab)
- Added debug msg of possible spdlog failure (69e7ea0)
- Added debug msg of possible spdlog failure (352effc)
- Fixed debug problem (f8b2cef)
- Added extra debug info (40c4ef8)
- catching EPIPE (d28fb64)
- Added extensive serial error logging (2dede12)
- Updated trace messages (eceaf9b)
- Changed the logging to all spdlog (ccd9249)
- Secured timestamped multiframe (2048bdd)
- Secured multiframe receive (32ce560)
- readSerialData loop removed as it is unused (34fecba)
- Fixed bug when receiving multiframe events (5d8b99f)
- Fixed debug info (711a887)
- Added debug info (b8c86b8)
- DEBUG_CAN4VSCP_RECEIVE is now always defined in testapp (68bdaca)
- Added test application (59f64ba)
- empty fields OK in config string (dcd1b9a)
- Added syslog (0b254fd)
- Handling udp debug host/port setting correctly (99362fd)
- Adjusted codacy (a8924bd)
- Added debug macro (ab8b199)
- Hardened (95725b0)
- Fixed possible race conditions (d1cb662)
- fix: restore Codacy auth header (88b83e7)
- fix: restore scoped Codacy gating (7192f69)
- fix: revert Codacy changed-file scoping (8265b36)
- Initial plan (6ef79bf)
- Fix Codacy pull request gating (bd92ea9)
- Remove extra Codacy scope changes (284aaba)
- Initial plan (3ebdc7f)
- ...and 72 earlier commits (see `git log`)

## v1,1,1 - 2020-03-25

- Bumped version (8e1c36d)
- Bettered switching from text to vscp mode (6615ef0)
- Fixed problem with debug flags (2237ae2)
- Corrected build install path (77eaa14)
- Added info about minicom (a73a9c1)
- Added readme for tools (0013ea5)
- Removed copyright symbol (d242ca1)
- Corrected name for static lib (b6d496e)
- Fixed missing parenthesis in install part of Makefile (538c65d)
- Added windows build docs (a39b80b)
