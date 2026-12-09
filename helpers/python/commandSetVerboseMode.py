#!/usr/bin/env python3
#
# Set the adapter to verbose mode.
#
# Kept for old command lines. It is the same as:
#   can4vscp-tool.py -p PORT -b BAUD mode 0
#
# Usage: python3 commandSetVerboseMode.py [port] [baudrate]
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
sys.exit(tool.main(args + ['mode', '0']))
