# Build and install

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

> **Important.** The VSCP daemon runs as the user _vscp_, and serial ports are usually readable and writable only by the group _dialout_, so the _vscp_ user must be added to that group or the driver cannot open the port. This we can do with

```bash
sudo usermod -a -G dialout vscp
```
now restart the VSCP daemon with

```bash
sudo systemctl restart vscpd
```

Another method is to define a rule for USB serial adapters. You do this by adding a rule file to _/etc/udev/rules.d_

```bash
cd /etc/udev/rules.d
sudo touch  50-myusb.rules
sudo vim 50-myusb.rules 
```

add

```bash
KERNEL=="ttyUSB[0-9]*",MODE="0666"
```

to the file and reboot the machine. Note that this gives read/write permissions for all serial USB adapters 0-9.

Even another solution is to run the VSCP daemon as root user but this is not recommended for security reasons.

## Install with apt

Released packages (`vscpl1drv-can4vscp`) are served by the signed VSCP apt repository
[apt.vscp.org](https://apt.vscp.org), for Debian and Raspberry Pi OS (bullseye, bookworm and trixie) and Ubuntu (jammy and noble).
Add the repository once:

```bash
curl -fsSL https://apt.vscp.org/vscp-archive-keyring.gpg \
  | sudo tee /usr/share/keyrings/vscp-archive-keyring.gpg >/dev/null
. /etc/os-release
echo "deb [signed-by=/usr/share/keyrings/vscp-archive-keyring.gpg] https://apt.vscp.org/ $VERSION_CODENAME main" \
  | sudo tee /etc/apt/sources.list.d/vscp.list
sudo apt update
```

then install with

```bash
sudo apt install vscpl1drv-can4vscp
```

and `sudo apt upgrade` brings new releases. Not every release is built for
every distribution and architecture: if apt does not find the package or the
newest version, take it from the
[releases page](https://github.com/grodansparadis/vscpl1drv-can4vscp/releases). See the
[VSCP apt repository](https://github.com/grodansparadis/vscp/wiki/VSCP-apt-repository) wiki page for more.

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
