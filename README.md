
[![Linux CI](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-linux.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-linux.yml) [![Windows CI](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-windows.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-windows.yml) [![macOS CI](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-macos.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-macos.yml) [![Raspberry Pi 32-bit (armhf) CI](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-raspberry-pi-armhf.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-raspberry-pi-armhf.yml) [![Raspberry Pi 64-bit (arm64) CI](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-raspberry-pi-arm64.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/ci-raspberry-pi-arm64.yml) [![Codacy Check](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/codacy-check.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/codacy-check.yml) [![Codacy Analysis](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/codacy-analysis.yml/badge.svg)](https://github.com/grodansparadis/vscpl1drv-can4vscp/actions/workflows/codacy-analysis.yml)

# vscpl1drv-can4vscp - VSCP Level I CAN4VSCP Serial Driver

**Documentation:** <https://grodansparadis.github.io/vscpl1drv-can4vscp/>


![VSCP Logo](https://github.com/grodansparadis/vscp-logo/blob/master/logo_100.png)

vscpl1drv-can4vscp is a VSCP level I driver ([CANAL driver](https://docs.vscp.org/#canal)) for hardware devices that export there inner functionality with the [VSCP standard serial protocol (CAN4VSCP)](https://docs.vscp.org/spec/latest/#/./vscp_over_a_serial_channel_rs-232?id=general-frame-format). A typical such device is the [Frankfurt RS-232 module](https://grodansparadis.github.io/can4vscp-frankfurt-rs232/) from [Grodans Paradis AB](https://www.grodansparadis.com).

Several drivers can be loaded allowing simultaneous communication with several devices on different busses.

Filters/masks can be set to limit/select sub amount of events.

As the VSCP serial protocol is very generic this free serial protocol may also be the protocol to use for your own hardware which have some sort of serial port available.

## Important on Linux: access to the serial port

> The user that runs the program that loads the driver must be allowed to read and write the serial port, or the driver cannot open it. The VSCP daemon runs as the user **vscp**: add it to the group of the port (**dialout** on Debian, Ubuntu and Raspberry Pi OS) and restart the daemon:
>
> ```bash
> sudo usermod -a -G dialout vscp
> sudo systemctl restart vscpd
> ```
>
> For your own user (VSCP Works, vscp-cli): `sudo usermod -a -G dialout $USER`, then log out and in again. More in the [manual](https://grodansparadis.github.io/vscpl1drv-can4vscp/#/?id=important-on-linux-access-to-the-serial-port).

## Platforms

* Linux (amd64, Raspberry Pi)
* Windows
* macOS

## Driver for Linux

```bash
vscpl1drv-can4vscp.so
```

## Driver for Windows

vscpl1drv-can4vscp.dll 

## Driver for macOS

vscpl1drv-can4vscp.dylib

## Install location

### Linux & MacOS

The driver is installed in */var/lib/vscp/drivers/level1*

### Windows

The driver is installed in */program files/vscpd/drivers/level1*

## Configuration string - Windows

All level I drivers are configured using a semicolon separated configuration string.

```bash
port[;nBaud[;udphost[:udpport][;loglevel]]]
```

Fields can be left empty to keep their default, e.g. `/dev/ttyUSB0;;;debug`.

### port

The first parameter is the serial port to use (**COM1**, **COM2** and so on). 

This parameter is mandatory.

### nBaud

The second parameter is the code for the serial baud rate, see the table under *Configuration string - Linux & MacOS*. It defaults to **0**, which is 115200 baud.

### `udphost[:udpport]`

Optional target for UDP debug output, see [UDP debugging](#udp-debugging-flag-bit-30-or-configuration-string).

### loglevel

Optional level for syslog output: `trace`, `debug`, `info`, `warn`, `error`, `critical` or `off`. Defaults to `info`. Ignored on Windows.


## Configuration string -  Linux & MacOS

All level I drivers are configured using a semicolon separated configuration string.

```bash
port[;nBaud[;udphost[:udpport][;loglevel]]]
```

Fields can be left empty to keep their default, e.g. `/dev/ttyUSB0;;;debug`.

### port

The first parameter is the serial port to use (*/dev/ttyS0*, */dev/ttyS1*, */dev/ttyUSB0*, */dev/ttyUSB1* and so on). 

This parameter is mandatory.

### nBaud

The second parameter is the code for the serial baud rate between the computer and the CAN4VSCP adapter. It defaults to **0**, which is 115200 baud.

The adapter always starts at 115200 baud and does not remember a changed rate. When another code is given, the driver connects at 115200 baud, tells the adapter to switch to the new rate, switches the computer's serial port after the adapter has acknowledged, and checks that the adapter answers at the new rate. If the driver is restarted while the adapter is still running at the configured rate, the driver finds it there. If the adapter is restarted while the driver is running and reopen (flag bit 6) is enabled, the driver switches the link again.

### `udphost[:udpport]`

Optional target for UDP debug output, see [UDP debugging](#udp-debugging-flag-bit-30-or-configuration-string). An IPv6 address with a port is written `[address]:port`.

### loglevel

Optional level for syslog output: `trace`, `debug`, `info`, `warn`, `error`, `critical` or `off`. Defaults to `info`.

| Baudrate | Code | Error  | Windows | Linux |
 | :--------: | :----: | :-----:  | :-------: | :-----: |
 | 115200   | 0    | -1.36% | yes     | yes   |
 | 128000   | 1    | -2.34% | yes     | no    |
 | 230400   | 2    | -1.36% | no      | yes   |
 | 256000   | 3    | -2.34% | yes     | no    |
 | 460800   | 4    | 8.51%  | no      | no    |
 | 500000   | 5    | 0%     | yes     | yes   |
 | 625000   | 6    | 0%     | bad     | no    |
 | 921600   | 7    | -9.58% | no      | bad   |
 | 1000000  | 8    | 16.67% | no      | bad   |
 | 9600     | 9    | 0.16%  | yes     | yes   |
 | 19200    | 10   | 0,16%  | yes     | yes   |
 | 38400    | 11   | 0,16%  | yes     | yes   |
 | 57600    | 12   | 0.94%  | yes     | yes   |

The Windows and Linux columns show the results of earlier tests. On Linux the driver can now set any rate, also the non standard ones, but whether a rate works depends on the USB serial adapter and on the error in the adapter's clock.

Tests on Windows and Linux have been done on a Windows 10 machine and on a Ubuntu machine with the USB serial adapter that ship with [Frankfurt RS-232](https://grodansparadis.github.io/can4vscp-frankfurt-rs232/).

### Typical settings for VSCP daemon config for Linux

The entry in `drivers.level1` of the [VSCP daemon's](https://github.com/grodansparadis/vscp-tcpip-daemon) `/etc/vscp/vscpd.json`:

```json
{
  "enable": true,
  "name": "can4vscp",
  "config": "/dev/ttyUSB0",
  "flags": 0,
  "translation": 2,
  "path": "/var/lib/vscp/drivers/level1/vscpl1drv-can4vscp.so",
  "guid": "FF:FF:FF:FF:FF:FF:FF:F5:01:00:00:00:00:00:00:00"
}
```

Remember to give the daemon's user access to the serial port (see [Important on Linux](#important-on-linux-access-to-the-serial-port)). Leave the last two bytes of the GUID zero: they hold the nickname of each node.

### Typical settings for VSCP daemon config for Windows

```json
{
  "enable": true,
  "name": "can4vscp",
  "config": "COM1",
  "flags": 0,
  "translation": 2,
  "path": "C:\\ProgramData\\vscp\\drivers\\level1\\vscpl1drv-can4vscp.dll",
  "guid": "FF:FF:FF:FF:FF:FF:FF:F5:01:00:00:00:00:00:00:00"
}
```


## Flags

 | Bits | Usage |
 | ----  | ----- |
 | Bit 0,1  | **Open Mode** <br> **0** - normal <br> **1** - Listen mode <br> **2** - Loopback mode <br> **3** - Reserved |
 | Bit 2    | If set the driver will not switch to VSCP mode. That is it must be in VSCP mode. Open will be faster. |
 | Bit 3    | If set the driver will wait for an ACK from the physical device for every sent frame. This will slow down sending but make transmission very secure. |
 | Bit 4    | Enable timestamp. The timestamp will be written by the hardware instead of the driver. |
 | Bit 5    | Enable hardware handshake.  |
 | Bit 6    | Enable reopen. If the interface has been inactive for two minutes the driver reopens it logically (soft open). |
 | Bit 7    | Enable strict mode. Driver will terminate on all errors.  |
 | Bit 8-29 | Reserved.  |
 | Bit 30   | Send debug output as UDP datagrams to 127.0.0.1:9999, see *UDP debugging*. |
 | Bit 31   | Debug logging, see *Debug logging*. |


## Status return

The **CanalGetStatus** call returns the status structure with the channel_status member having the following meaning:

 | Bit      | Description |
 | ---      | ----------- |
 | Bit 0-7  | TX Error Counter. |
 | Bit 8-15 | RX Error Counter. |
 | Bit 16   | Overflow. Cleared by status read. |
 | Bit 17   | RX Warning. |
 | Bit 18   | TX Warning. |
 | Bit 19   | TX bus passive. |
 | Bit 20   | RX bus passive. |
 | Bit 21   | Reserved. |
 | Bit 22   | Reserved. |
 | Bit 23   | Reserved. |
 | Bit 24   | Reserved. |
 | Bit 25   | Reserved. |
 | Bit 26   | Reserved. |
 | Bit 27   | Reserved. |
 | Bit 28   | Reserved. |
 | Bit 29   | Bus Passive. |
 | Bit 30   | Bus Warning status. |
 | Bit 31   | Bus off status |

## Serial Protocol

You can find the description of the VSCP serial protocol in the [VSCP specification](https://docs.vscp.org/spec/latest/#/./vscp_over_a_serial_channel_rs-232?id=general-frame-format).

## Install the driver on Windows



## Install the driver on Linux

Install Debian package

```bash
> sudo apt install ./vscpl2drv-can4vscp_1.1.0-1_amd64.deb
```

Or you can build it yourself using the latest version from the repositories [release section](https://github.com/grodansparadis/vscpl1drv-can4vscp/releases).

or

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
cpack  

For a debug build, use `-DCMAKE_BUILD_TYPE=Debug`.

cpack only if you wnt to build install packages

### Privileges on serial port

Depending on which user you run the VSCP daemon as you may have to give the vscp daemon read/write access to the serial port where the CAN4VSCP adapter is connected to (ttyS0, ttyS1, ttyUSB0, ttyUSB1....). 

The VSCP daemon is by default running as the user _vscp_ and a serial adapter usually have read/write access to a group called _dialout_ so we need to add the _vscp_ user to this group. This we can do with

```bash
sudo usermod -a -G dialout vscp
```
now restart the VSCP daemon with

```bash
sudo systemctl restart vscpd
```

Another method is to define a rule for USB serial adapters. You do this by adding a rule file to _/etc/dev/rules.d_

```bash
cd /etc/uidev/rules.d
sudo touch  50-myusb.rules
sudo vim 50-myusb.rules 
```

add

```bash
KERNEL=="ttyUSB[0-9]*",MODE="0666"
```

to the file and reboot the machine. Note that this gives read/write permissions for all serial USB adapters 0-9.

Even another solution is to run the VSCP daemon as root user but this is not recommended for security reasons.

## Install the driver on Linux using vscp private repository

**Warning !!!** *Currently this is very much experimental*

```bash
wget -O - http://apt.vscp.org/apt.vscp.org.gpg.key | sudo apt-key add -
```

then add

```bash
deb http://apt.vscp.org/debian buster main
deb http://apt.vscp.org/debian eoan main
```

to the file

```bash
/etc/apt/sources.list
```

replace **eoan** with the os-release you have installed and **debian** to *debian*, *ubuntu* or *raspbian*

## Install the driver on Windows
Install using the binary install file in the release section.

## How to build the driver on Linux

```bash
git clone https://github.com/grodansparadis/vscpl1drv-can4vscp.git
cd vscpl1drv-can4vscp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

Default install folder is **/var/lib/vscp/drivers/level1**

You need *build-essentials* and *git* installed on your system.

```bash
sudo apt update && sudo apt -y upgrade
sudo apt install build-essential git
```


## How to build the driver on Windows

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release
```

## Install the driver on MacOS

Just unpack the file vscpl1drv-can4vscp-26.09.79-Darwin-arm64.tar.gz


## How to build the driver on macOS

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

## How to create install packages with CPack

After building with CMake, create platform-native install packages:

```bash
# Linux
cpack --config build/CPackConfig.cmake -G DEB
cpack --config build/CPackConfig.cmake -G RPM
cpack --config build/CPackConfig.cmake -G TGZ

# Windows
cpack --config build/CPackConfig.cmake -C Release -G NSIS
cpack --config build/CPackConfig.cmake -C Release -G ZIP

# macOS
cpack --config build/CPackConfig.cmake -G TGZ
```

The repository CI includes a Homebrew install step on macOS from the generated CPack tarball.



## Troubleshooting

#### Debugging

The driver has two debug facilities that can be used to investigate problems.

#### Debug logging (flag bit 31)

Set bit 31 (**0x80000000**) in the driver flags to make the driver write verbose debug messages to the standard log output of the host application and, on Linux and macOS, to syslog. Without this bit the driver logs at `info` level, and syslog at the level given in the configuration string.

On Linux check syslog with

```bash
cat /var/log/syslog | grep vscpl1drv-can4vscp
```

```xml
flags="0x80000000"
```

#### UDP debugging (flag bit 30 or configuration string)

The driver can send all its debug output as text datagrams over UDP. This makes it possible to follow driver internals live from another machine without touching the log configuration of the host application. The UDP output always includes debug messages; it does not change what goes to the standard log output or syslog.

Enable it in one of two ways:

1. Add the target as the third parameter of the configuration string. The target can be a host name or an address. The port defaults to **9999**.

```xml
config="/dev/ttyUSB0;0;192.168.1.20:9999"
```

2. Set bit 30 (**0x40000000**) in the driver flags to send to the default target 127.0.0.1:9999.

```xml
flags="0x40000000"
```

Listen to the debug stream with any UDP tool, for example

```bash
nc -klu 9999
```

Each datagram is a single log line on the form `level: message`, e.g.

```
debug: [vscpl1drv-can4vscp] Open of port [/dev/ttyUSB0] successful
```

#### Talk to the adapter directly

`helpers/python/can4vscp-tool.py` talks to the adapter without the driver, which helps to tell an adapter or cable problem from a driver problem. Stop any program that uses the driver first, because only one program can use the serial port.

On Linux and macOS it needs only Python 3. On Windows, or for the non standard baud rates, install pyserial (`pip install pyserial`).

```bash
python3 helpers/python/can4vscp-tool.py ports                      # list serial ports
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 noop        # is the adapter there?
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 caps        # its capabilities
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 selftest    # check adapter, nothing on the bus
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 open        # start CAN traffic (--listen, --loopback)
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 monitor     # show CAN frames until Ctrl+C
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 send 0x123 1 2 3
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 close
python3 helpers/python/can4vscp-tool.py -p /dev/ttyUSB0 baud 460800 # then use -b 460800
```

CAN frames are shown as VSCP events, with the sender's nickname, the priority and, for measurements, the value and unit:

```
15:51:56 MULTI_FRAME_CANAL seq=15
    MEASUREMENT.TEMPERATURE from 0x02 prio 3: 23.02 °C (sensor 2)  [id=0x0C0A0602 dlc=4 data=8a 82 08 fe]
    MEASUREMENT.TEMPERATURE from 0x02 prio 3: -3.72 °C (sensor 1)  [id=0x0C0A0602 dlc=4 data=89 82 fe 8c]
```

`--no-vscp` shows plain CAN frames instead. The class, type and unit names are in `helpers/python/vscp_names.py`, generated from the vscp headers by `helpers/python/gen-vscp-names.py`.

`selftest` checks that the adapter answers and how it reports its capabilities, and closes it again. `selftest --loopback` also sends a test frame in loopback mode and checks that it comes back with the same CAN id. Use `--loopback` only with firmware that has the LISTEN/LOOPBACK fix: older Frankfurt RS-232 firmware swaps the two modes, and a frame sent in listen only mode makes the adapter stop answering until it is power cycled. For the same reason, do not `send` after `open --listen`.

Set `CAN4VSCP_PORT` to skip `-p`, and add `-v` to see the raw bytes. `--help` lists every command. The tool exits with 0 when the adapter answered OK, 1 when it did not answer or refused, and 2 for a usage or port error, so it can be used in scripts.

The older `commandNoop.py`, `commandClose.py`, `commandSetVerboseMode.py` and `receive.py` scripts still work with the same arguments (`port baudrate`); they now run the tool.

### Access rights

The VSCP daemon, VSCP Works or other software that use this driver need to have read/write privileges to any serial ports or similar. For a serial port the easiest way is to issue

```
chmod a+rw /dev/ttyUSB0
```

replacing the port with the port you want to use. If this solve the problem you know it is an access rights problem and you can configure correct access rights. In most cases it may not be a good choice to give read/write access to everyone as we do here.

The right way to accomplished this is by adding the user to the "dialout" group. Like this

´´´bash
sudo adduser vscp dialout
´´´
Even another method is to create udev rule that allow users access to the ports. Create a file _/etc/udev/rules.d/50-myusb.rules_ and add

```bash
KERNEL=="ttyUSB[0-9]*",MODE="0666"
KERNEL=="ttyACM[0-9]*",MODE="0666"
```

to it and restart or unplug/replug the device.  Beware that right 666 is as devilish as it looks and give all rights to everyone.

#### Port name/path change after configuration

As with all USB serial ports on Linux there is a chance that they change position in the USB enumeration tree. That is a port you known as _/dev/ttyUSB0_ becomes _/dev/ttyUSB1_ or something like that when you do a change in your configuration. 

The solution to this problem is to make a udev rule. Check [this writeup](https://askubuntu.com/questions/1021547/writing-udev-rule-for-usb-device) on how to do this. A typical example is from one of the test machines here with two USB serial ports. One for an electric meter and one for a CAN4VSCP serial device. It is setup like this

```bash
ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="7523", KERNELS=="1-1.4", SYMLINK+="electric_meter"
ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="7523", KERNELS=="1-1.5", SYMLINK+="vscp_serial0"
```

The serial adapter has the same vendor id and the same product id so we use the enumeration tree to distinguish between them.


---

There are many Level I drivers (CANAL drivers) available in VSCP & Friends framework that can be used with both VSCP Works and the VSCP Daemon (vscpd) and other tools that interface the drivers using the CANAL standard interface. Added to that many Level II and Level III drivers are available that can be used with the VSCP Daemon.

Level I drivers is documented [here](https://docs.vscp.org/vscpd/latest/#/level_i_drivers).

Level II drivers is documented [here](https://docs.vscp.org/vscpd/latest/#/level_ii_drivers)


The VSCP project homepage is here <https://www.vscp.org>.

The [manual](https://docs.vscp.org/vscpd/latest) for vscpd contains full documentation. Other documentation can be found on the  [documentation portal](https://docs.vscp.org).

The vscpd source code may be downloaded from <https://github.com/grodansparadis/vscp>. Source code for other system components of VSCP & Friends are here <https://github.com/grodansparadis>

----

Copyright © 2000-2026 Ake Hedman and contributors, [the VSCP project](https://www.vscp.org)

## Manual as PDF

The whole manual is available as a PDF:
[vscpl1drv-can4vscp.pdf](https://github.com/grodansparadis/vscpl1drv-can4vscp/releases/download/docs-latest/vscpl1drv-can4vscp.pdf) (latest, made from the docs on master).
Every release includes the PDF manual of its own version, made by the
**PDF manual** workflow; see [docs/tools/README.md](docs/tools/README.md).
