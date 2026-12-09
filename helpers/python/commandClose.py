#!/usr/bin/env python3
#
# Stop CAN traffic on the adapter.
#
# Kept for old command lines. It is the same as:
#   can4vscp-tool.py -p PORT -b BAUD close
#
# Usage: python3 commandClose.py [port] [baudrate]
#

import importlib.util
import os
import sys

_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "can4vscp-tool.py")
_spec = importlib.util.spec_from_file_location("can4vscp_tool", _path)
tool = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tool)

args = []
if len(sys.argv) >= 2:
    args += ["-p", sys.argv[1]]
if len(sys.argv) >= 3:
    args += ["-b", sys.argv[2]]
sys.exit(tool.main(args + ['close']))
