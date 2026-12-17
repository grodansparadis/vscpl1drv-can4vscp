# vscpl1drv-can4vscp


vscpl1drv-can4vscp is a VSCP level I driver ([CANAL driver](https://grodansparadis.github.io/vscp-doc-canal)) for hardware devices that export there inner functionality with the [VSCP standard serial protocol (CAN4VSCP)](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_a_serial_channel_rs-232). A typical such device is the [Frankfurt RS-232 module](https://grodansparadis.github.io/can4vscp-frankfurt-rs232/) from [Grodans Paradis AB](https://www.grodansparadis.com).

Several drivers can be loaded allowing simultaneous communication with several devices on different busses.

Filters/masks can be set to limit/select sub amount of events.

The driver has blocking send and receive (`CanalBlockingSend`, `CanalBlockingReceive`) on all platforms, so the VSCP daemon waits for frames instead of polling. A timeout of 0 waits forever.

As the VSCP serial protocol is very generic this free serial protocol may also be the protocol to use for your own hardware which have some sort of serial port available.

## Important on Linux: access to the serial port

> **The user that runs the program that loads the driver must be allowed to read and write the serial port.** Otherwise the driver cannot open the port and is not used. The VSCP daemon logs this as *CanalOpen of the level I driver failed (handle 0)* (older daemons: *Failed to open driver. Will not use it!*).

The [VSCP daemon](https://github.com/grodansparadis/vscp-tcpip-daemon) runs as the user **vscp**. Serial ports (`/dev/ttyUSB0`, `/dev/ttyACM0`, `/dev/ttyS0`, …) belong to the group **dialout** on Debian, Ubuntu and Raspberry Pi OS (`uucp` on some other distributions). Add the vscp user to that group and restart the daemon:

```bash
sudo usermod -a -G dialout vscp
sudo systemctl restart vscpd
```

Check it:

```bash
ls -l /dev/ttyUSB0          # crw-rw---- 1 root dialout ... : the group of the port
id vscp                     # dialout must be listed among the groups
```

If the port has another group, use that one: `sudo usermod -a -G "$(stat -c %G /dev/ttyUSB0)" vscp`.

The same applies to your own user when you use the driver in [VSCP Works](https://github.com/grodansparadis/vscp-works-qt), [vscp-cli](https://github.com/grodansparadis/vscp-cli) or the [VSCP Simulator](https://github.com/grodansparadis/vscp-simulator): `sudo usermod -a -G dialout $USER`, then log out and in again (a new group is only seen by new logins).

See [Troubleshooting](troubleshooting.md#access-rights) for udev rules and other ways.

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

The driver is installed in the `drivers\level1` folder of the program that uses it, for the VSCP daemon `C:\ProgramData\vscp\drivers\level1`.
