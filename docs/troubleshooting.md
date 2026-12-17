# Troubleshooting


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

```bash
sudo usermod -a -G dialout vscp
sudo systemctl restart vscpd
```

For your own user (VSCP Works, vscp-cli) use `sudo usermod -a -G dialout $USER` and log out and in again.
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
