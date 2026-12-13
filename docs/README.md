# vscpl1drv-can4vscp


vscpl1drv-can4vscp is a VSCP level I driver ([CANAL driver](https://docs.vscp.org/#canal)) for hardware devices that export there inner functionality with the [VSCP standard serial protocol (CAN4VSCP)](https://docs.vscp.org/spec/latest/#/./vscp_over_a_serial_channel_rs-232?id=general-frame-format). A typical such device is the [Frankfurt RS-232 module](https://grodansparadis.github.io/can4vscp-frankfurt-rs232/) from [Grodans Paradis AB](https://www.grodansparadis.com).

Several drivers can be loaded allowing simultaneous communication with several devices on different busses.

Filters/masks can be set to limit/select sub amount of events.

As the VSCP serial protocol is very generic this free serial protocol may also be the protocol to use for your own hardware which have some sort of serial port available.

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
