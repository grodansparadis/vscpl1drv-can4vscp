# CAN4VSCP

This is a CANAL driver for the CAN4VSCP CAN Controller for windows

## Config

`CanalGetDriverInfo()` returns the XML in [driverinfo_windows.xml](../common/driverinfo_windows.xml). It describes the configuration string and the flags. After a change in that file, run `scripts/gen-driverinfo.py` to update `src/common/driverinfo.h`.