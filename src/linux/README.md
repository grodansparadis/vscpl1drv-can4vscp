# CAN4VSCP

This is a Linux driver for the can4vscp interface.

The company can be found at https://www.grodansparadis.com

## Config

`CanalGetDriverInfo()` returns the XML in [driverinfo_linux.xml](../common/driverinfo_linux.xml). It describes the configuration string and the flags. After a change in that file, run `scripts/gen-driverinfo.py` to update `src/common/driverinfo.h`.

Copyright (C) 2000-2026 Ake Hedman, Grodans Paradis AB - MIT license.