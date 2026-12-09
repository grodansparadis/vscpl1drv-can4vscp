% VSCPL1DRV-CAN4VSCP(1) VSCP Level I can4vscp serial driver
% Copyright (C) 2000-2026 Ake Hedman and contributors, [the VSCP project](https://www.vscp.org)
% January 10, 2020

# NAME

vscpl1drv-can4vscp - VSCP Level I CAN4VSCP Serial Driver

# SYNOPSIS

vscpl1drv-can4vscp

# DESCRIPTION

VSCP level I driver (CANAL driver) for hardware devices that export there inner functionality with the VSCP standard serial protocol (CAN4VSCP). A typical such device is the Frankfurt RS-232 module from Grodans Paradis.

Several drivers can be loaded allowing simultaneous communication with several devices on different busses.

Filters/masks can be used to limit/select sub amount of events.

As the VSCP serial protocol is very generic this free serial protocol may also be the protocol to use for your own hardware which have some sort of serial port available.

## Configuration string - Windows


```
port[;nBaud[;udphost[:udpport][;loglevel]]]
```

#### port
The first parameter is the serial port to use (COM1, COM2 and so on). This parameter is mandatory.

#### nBaud
The second parameter is the code for the serial baud rate between the computer and the adapter (see Baudrate codes). It defaults to 0, which is 115200 baud. The adapter always starts at 115200 baud; for another code the driver tells the adapter to switch and then switches the computer's port after the adapter has acknowledged.

#### udphost[:udpport]
The third parameter is optional and enables UDP debugging. If given, all driver debug output is also sent as UDP datagrams to this host. The port defaults to 9999. See the DEBUGGING section.

#### loglevel
Optional level for syslog output: trace, debug, info, warn, error, critical or off. Defaults to info. Ignored on Windows.

### Configuration string - Linux

```
port[;nBaud[;udphost[:udpport][;loglevel]]]
```

#### port
The first parameter is the serial port to use (*/dev/ttyS0*, */dev/ttyS1*, */dev/ttyUSB0*, */dev/ttyUSB1* and so on). This parameter is mandatory.

#### nBaud
The second parameter is the code for the serial baud rate between the computer and the adapter (see Baudrate codes). It defaults to 0, which is 115200 baud. The adapter always starts at 115200 baud; for another code the driver tells the adapter to switch and then switches the computer's port after the adapter has acknowledged.

#### udphost[:udpport]
The third parameter is optional and enables UDP debugging. If given, all driver debug output is also sent as UDP datagrams to this host. The port defaults to 9999. See the DEBUGGING section.

#### loglevel
Optional level for syslog output: trace, debug, info, warn, error, critical or off. Defaults to info. Ignored on Windows.

### Baudrate codes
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

Tests on Windows and Linux have been done on a Windows 10 machine and on a Ubuntu machine with the USB serial adapter that ship with the Frankfurt RS-232 module from Grodans Paradis AB.

## VSCP Daemon configuration
Typical settings for VSCP daemon config

```xml
<driver enable="true" >
    <name>can4vscp</name>
    <config>/dev/ttyUSB0</config>
    <path>/usr/lib/drivers/level1/vscpl1_can4vscpdrv.so</path>
    <flags>0</flags>
    <guid>00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00</guid>
</driver>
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
 | Bit 30 | Enable UDP debugging. Debug output is sent as UDP datagrams to 127.0.0.1:9999 or to the target given as *udphost[:udpport]* in the configuration string. |
 | Bit 31 | Debug logging to the standard log output and, on Linux and macOS, syslog.  |

## Debugging

Set bit 31 (0x80000000) in the driver flags to make the driver write verbose debug messages using the standard log output (spdlog/syslog) of the host application.

The driver can also mirror all its debug output as text datagrams over UDP (VSCP-UDP debugging). This makes it possible to follow driver internals live from another machine. The UDP output always includes debug messages; it does not change what goes to the standard log output or syslog.

Enable UDP debugging either by adding the target as the third parameter of the configuration string, for example

```
/dev/ttyUSB0;0;192.168.1.20:9999
```

or by setting bit 30 (0x40000000) in the driver flags to send to the default target 127.0.0.1:9999.

Listen to the debug stream with any UDP tool, for example

```
nc -klu 9999
```

Each datagram is a single log line on the form `level: message`.

## Status return

The CanalGetStatus call returns the status structure with the channel_status member having the following meaning:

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

You can find the description of the VSCP serial protocol in the [VSCP specification](https://docs.vscp.org/spec/latest/#/./vscp_over_a_serial_channel_rs-232).

---

There are many Level I drivers (CANAL drivers) available in VSCP & Friends framework that can be used with both VSCP Works and the VSCP Daemon (vscpd) and other tools that interface the drivers using the CANAL standard interface. Added to that many Level II and Level III drivers are available that can be used with the VSCP Daemon.


# SEE ALSO

`vscpd` (8).
`vscp.conf` (5).
`vscpworks` (1).
`vscpcmd` (1).
`vscp-makepassword` (1).
`vscphelperlib` (1).

The VSCP project homepage is here <https://www.vscp.org>.

The [manual](https://docs.vscp.org/vscpd/latest/#/) for vscpd contains full documentation. Other documentation can be found (here)[https://docs.vscp.org/].

The can4vscp source code may be downloaded from [https://github.com/grodansparadis/vscpl1drv-logger]. 

# COPYRIGHT
Copyright 2000-2026 Åke Hedman, Grodans Paradis AB - MIT license.

# AUTHORS
Åke Hedman, Grodans Paradis AB.