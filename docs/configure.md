# Configuration and flags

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

Optional target for UDP debug output, see [UDP debugging](troubleshooting.md?id=udp-debugging-flag-bit-30-or-configuration-string).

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

Optional target for UDP debug output, see [UDP debugging](troubleshooting.md?id=udp-debugging-flag-bit-30-or-configuration-string). An IPv6 address with a port is written `[address]:port`.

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

Remember to give the daemon's user access to the serial port (see [Important on Linux](README.md#important-on-linux-access-to-the-serial-port)). Leave the last two bytes of the GUID zero: they hold the nickname of each node.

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
