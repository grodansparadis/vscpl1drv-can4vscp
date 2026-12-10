#!/usr/bin/env python3
"""Load a built driver and check that a host program can use it.

    check-driver.py <path to vscpl1drv-can4vscp.so/.dll/.dylib>

Checks that the library loads, that it exports all CANAL functions, and that
CanalGetDriverInfo() returns XML. No adapter is needed.
"""

import ctypes
import os
import sys

FUNCTIONS = [
    "CanalOpen", "CanalClose", "CanalGetLevel", "CanalSend",
    "CanalBlockingSend", "CanalReceive", "CanalBlockingReceive",
    "CanalDataAvailable", "CanalGetStatus", "CanalGetStatistics",
    "CanalSetFilter", "CanalSetMask", "CanalSetBaudrate", "CanalGetVersion",
    "CanalGetDllVersion", "CanalGetVendorString", "CanalGetDriverInfo",
]


def main():
    """Check the driver given on the command line."""
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    driver = ctypes.CDLL(os.path.abspath(sys.argv[1]))
    missing = [name for name in FUNCTIONS if not hasattr(driver, name)]
    if missing:
        print("Not exported: " + ", ".join(missing))
        return 1
    driver.CanalGetDriverInfo.restype = ctypes.c_char_p
    info = driver.CanalGetDriverInfo()
    if not info.startswith(b"<?xml") or b"</config>" not in info:
        print("CanalGetDriverInfo() does not return the driver XML")
        return 1
    print("OK: %d functions, %d bytes of driver information"
          % (len(FUNCTIONS), len(info)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
