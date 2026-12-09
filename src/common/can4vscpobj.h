// can4vscpobj.h:
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version
// 2 of the License, or (at your option) any later version.
//
// This file is part of the VSCP (http://www.vscp.org)
//
// Copyright (C) 2000-2026 Ake Hedman and contributors, [the VSCP project](https://www.vscp.org)
//
// This file is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this file see the file COPYING.  If not, write to
// the Free Software Foundation, 59 Temple Place - Suite 330,
// Boston, MA 02111-1307, USA.
//

#if !defined(CAN4VSCPDRV_H__6F5CD90E_ACF7_459A_9ACB_849A57595639__INCLUDED_)
#define CAN4VSCPDRV_H__6F5CD90E_ACF7_459A_9ACB_849A57595639__INCLUDED_

#ifdef WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef PATH_MAX
#define PATH_MAX MAX_PATH
#endif

#include <windows.h>
#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "com-win32.h"

#else

#define _POSIX
#include <stdio.h>
#include <unistd.h>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
typedef dispatch_semaphore_t vscp_sem_t;
#else
#include <semaphore.h>
typedef sem_t vscp_sem_t;
#endif
#include <string.h>
#include <limits.h>
#include <pthread.h>
#include <syslog.h>
#include <com.h>

#endif

#include <stdio.h>
#include <atomic>
#include <canal.h>
#include <vscp.h>
#include <vscp-serial.h>
#include <canal-macro.h>
#include <dllist.h>

#include <vscp-can4vscp-serial.h>
#include "can4vscp-log.h"

#include <memory>

// define to create a file c:/tmp/can4vscp.txt with input and
// stat machine data for debugging
// #define DEBUG_CAN4VSCP_RECEIVE

// Flags
#define CAN4VSCP_FLAG_ENABLE_NO_SWITCH_TO_NEW_MODE 0x00000004
#define CAN4VSCP_FLAG_ENABLE_WAIT_FOR_ACK          0x00000008
#define CAN4VSCP_FLAG_ENABLE_TIMESTAMP             0x00000010
#define CAN4VSCP_FLAG_ENABLE_HARDWARE_HANDSHAKE    0x00000020
#define CAN4VSCP_FLAG_ENABLE_REOPEN                0x00000040
#define CAN4VSCP_FLAG_ENABLE_STRICT                0x00000080
#define CAN4VSCP_FLAG_ENABLE_UDP_DEBUG             0x40000000
#define CAN4VSCP_FLAG_ENABLE_DEBUG                 0x80000000

// Mutexes
#define CANAL_DLL_CAN4VSCPDRV_OBJ_MUTEX      TEXT("___CANAL__DLL_CAN4VSCPDRV_OBJ_MUTEX____")
#define CANAL_DLL_CAN4VSCPDRV_RECEIVE_MUTEX  TEXT("___CANAL__DLL_CAN4VSCPDRV_RECEIVE_MUTEX____")
#define CANAL_DLL_CAN4VSCPDRV_TRANSMIT_MUTEX TEXT("___CANAL__DLL_CAN4VSCPDRV_TRANSMIT_MUTEX____")
#define CANAL_DLL_CAN4VSCPDRV_RESPONSE_MUTEX TEXT("___CANAL__DLL_CAN4VSCPDRV_RESPONSE_MUTEX____")

// Max messages in input queue
#define CAN4VSCP_MAX_RCVMSG 4096

// Max messages in output queue
#define CAN4VSCP_MAX_SNDMSG 4096

// Max number of response messages in response queue
#define CAN4VSCP_MAX_RESPONSEMSG 32

// Capabilities for this driver
#define CAN4VSCP_DRIVER_MAX_VSCP_FRAMES  2
#define CAN4VSCP_DRIVER_MAX_CANAL_FRAMES 10

// Soft open timeout in milliseconds
// If enabled, i/f inactivity for more than this timeout
// will reopen the i/f in a soft way and continue with
// that until activity is detected.
#define SOFT_OPEN_TIMEOUT 120000 // Two minutes

// Size of a frame send buffer. Must hold the worst case byte stuffed
// frame for a 256 byte payload (2 * (7 + 256) bytes, see
// can4vscp_buildFrame).
#define CAN4VSCP_SEND_BUFFER_SIZE 600

// Driver info in BINHEX
#ifdef WIN32
#define DRIVERINFO                                                                                                     \
  "PD94bWwgdmVyc2lvbiA9ICIxLjAiIGVuY29kaW5nID0gIlVURi04IiA/"                                                           \
  "Pgo8Y29uZmlnPgogICAgPGRlc2NyaXB0aW9uPkNBTjRWU0NQIHN0YW5kYXJkIHNlcmlhbCBkcml2ZXIuPC9kZXNjcmlwdGlvbj4KICAgIDxsZXZlbD" \
  "4xPC9sZXZlbD4KICAgIDxibG9ja2luZz55ZXM8L2Jsb2NraW5nPgogICAgPGluZm8+"                                                 \
  "aHR0cDovL2h0dHA6Ly93d3cuZ3JvZGFuc3BhcmFkaXMuY29tL2ZyYW5rZnVydC9yczIzMi9tYW51YWwvZG9rdS5waHA/"                       \
  "aWQ9dGhlX2NhbjR2c2NwX21vZGU8L2luZm8+CiAgICA8aXRlbXM+"                                                               \
  "CiAgICAgICAgPGl0ZW0gcG9zPSIwIiB0eXBlPSJzdHJpbmciIGRlc2NyaXB0aW9uPSJTZXJpYWwgcG9ydCAoY29tMSwgY29tMi4uLikiIGluZm89Ii" \
  "IgLz4KICAgICAgICA8aXRlbSBwb3M9IjEiIHR5cGU9ImNob2ljZSIgb3B0aW9uYWw9InRydWUiIGRlc2NyaXB0aW9uPSJCYXVkcmF0ZSBjb2RlIiBp" \
  "bmZvPSJodHRwOi8vd3d3LnZzY3Aub3JnL2RvY3MvdnNjcGQvZG9rdS5waHA/"                                                       \
  "aWQ9bGV2ZWwxX2RyaXZlcl9jYW40dnNjcCNwYXJhbWV0ZXJfc3RyaW5nIj4KICAgICAgICAgICAgPGNob2ljZSB2YWx1ZT0iMCIgZGVzY3JpcHRpb2" \
  "4gPSAiMCAtIDExNTIwMCAoRGVmYXVsdCB2YWx1ZSkiIC8+"                                                                     \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjEiIGRlc2NyaXB0aW9uID0gIjEgLSAxMjgwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjMiIGRlc2NyaXB0aW9uID0gIjIgLSAyMzA0MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjQiIGRlc2NyaXB0aW9uID0gIjMgLSAyNTYwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjUiIGRlc2NyaXB0aW9uID0gIjQgLSA0NjA4MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjYiIGRlc2NyaXB0aW9uID0gIjUgLSA1MDAwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjciIGRlc2NyaXB0aW9uID0gIjYgLSA2MjUwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjgiIGRlc2NyaXB0aW9uID0gIjcgLSA5MjE2MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjkiIGRlc2NyaXB0aW9uID0gIjggLSAxMDAwMDAwIiAvPgogICAgICAgICAgICA8Y2hvaWNlIHZhbH" \
  "VlPSIwIiBkZXNjcmlwdGlvbiA9ICI5IC0gOTYwMCIgLz4KICAgICAgICAgICAgPGNob2ljZSB2YWx1ZT0iMTAiIGRlc2NyaXB0aW9uID0gIjEwIC0g" \
  "MTkyMDAiIC8+"                                                                                                       \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjExIiBkZXNjcmlwdGlvbiA9ICIxMSAtIDM4NDAwIiAvPgogICAgICAgICAgICA8Y2hvaWNlIHZhbH" \
  "VlPSIxMiIgZGVzY3JpcHRpb24gPSAiMTIgLSA1NzYwMCIgLz4KICAgICAgICA8L2l0ZW0+CiAgICA8L2l0ZW1zPgoJCiAgICA8ZmxhZ3M+"         \
  "CiAgICAgICAgPGJpdCBwb3M9IjAiIHdpZHRoPSIyIiB0eXBlPSJjaG9pY2UiIGRlc2NyaXB0aW9uPSIiIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcm" \
  "cvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiA+"                                         \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjAiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjEiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBsaXN0ZW4gbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjIiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjMiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+CiAgICAgICAgPC9iaXQ+"                                                                                             \
  "CiAgICAgICAgPGJpdCBwb3M9IjIiIHdpZHRoPSIxIiB0eXBlPSJib29sIiBkZXNjcmlwdGlvbj0iSWYgc2V0IHRoZSBkcml2ZXIgd2lsbCBub3Qgc3" \
  "dpdGNoIHRvIFZTQ1AgbW9kZS4gVGhhdCBpcyBpdCBtdXN0IGJlIGluIFZTQ1AgbW9kZS4gT3BlbiB3aWxsIGJlIGZhc3Rlci4iIGluZm89Imh0dHA6" \
  "Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgICAgIDxiaXQgcG" \
  "9zPSIzIiB3aWR0aD0iMSIgdHlwZT0iYm9vbCIgZGVzY3JpcHRpb249IklmIHNldCB0aGUgZHJpdmVyIHdpbGwgd2FpdCBmb3IgYW4gQUNLIGZyb20g" \
  "dGhlIHBoeXNpY2FsIGRldmljZSBmb3IgZXZlcnkgc2VudCBmcmFtZS4gVGhpcyB3aWxsIHNsb3cgZG93biBzZW5kaW5nIGJ1dCBtYWtlIHRyYW5zbW" \
  "lzc2lvbiBpdCB2ZXJ5IHNlY3VyZS4iIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVy" \
  "X2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgICAgIDxiaXQgcG9zPSI0IiB3aWR0aD0iMSIgdHlwZT0iYm9vbCIgZGVzY3JpcHRpb249IklmIHNldCBlbm" \
  "FibGUgdGltZXN0YW1wLiBUaGUgdGltZXN0YW1wIHdpbGwgYmUgd3JpdHRlbiBieSB0aGUgaGFyZHdhcmUgaW5zdGVhZCBvZiB0aGUgZHJpdmVyLiIg" \
  "aW5mbz0iaHR0cDovL3d3dy52c2NwLm9yZy9kb2NzL3ZzY3BkL2Rva3UucGhwP2lkPWxldmVsMV9kcml2ZXJfY2FuNHZzY3AjZmxhZ3MiIC8+"       \
  "CiAgICAgICAgPGJpdCBwb3M9IjUiIHdpZHRoPSIxIiB0eXBlPSJib29sIiBkZXNjcmlwdGlvbj0iSWYgc2V0IGVuYWJsZSBoYXJkd2FyZSBoYW5kc2" \
  "hha2UuIiBpbmZvPSJodHRwOi8vd3d3LnZzY3Aub3JnL2RvY3MvdnNjcGQvZG9rdS5waHA/"                                             \
  "aWQ9bGV2ZWwxX2RyaXZlcl9jYW40dnNjcCNmbGFncyIgLz4KICAgICAgICA8Yml0IHBvcz0iNiIgd2lkdGg9IjEiIHR5cGU9ImJvb2wiIGRlc2NyaX" \
  "B0aW9uPSJJZiBzZXQgZW5hYmxlIHNvZnQgT3Blbi4iIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZl" \
  "bDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgPC9mbGFncz4KPC9jb25maWc+"
#else
#define DRIVERINFO                                                                                                     \
  "PD94bWwgdmVyc2lvbiA9ICIxLjAiIGVuY29kaW5nID0gIlVURi04IiA/"                                                           \
  "Pgo8Y29uZmlnPgogICAgPGRlc2NyaXB0aW9uPkNBTjRWU0NQIHN0YW5kYXJkIHNlcmlhbCBkcml2ZXIuPC9kZXNjcmlwdGlvbj4KICAgIDxsZXZlbD" \
  "4xPC9sZXZlbD4KICAgIDxibG9ja2luZz55ZXM8L2Jsb2NraW5nPgogICAgPGluZm8+"                                                 \
  "aHR0cDovL2h0dHA6Ly93d3cuZ3JvZGFuc3BhcmFkaXMuY29tL2ZyYW5rZnVydC9yczIzMi9tYW51YWwvZG9rdS5waHA/"                       \
  "aWQ9dGhlX2NhbjR2c2NwX21vZGU8L2luZm8+CiAgICA8aXRlbXM+"                                                               \
  "CiAgICAgICAgPGl0ZW0gcG9zPSIwIiB0eXBlPSJzdHJpbmciIGRlc2NyaXB0aW9uPSJTZXJpYWwgcG9ydCAoL2Rldi90dHlTMCwgL2Rldi90dHlTMS" \
  "4uLikiIGluZm89IiIgLz4KICAgICAgICA8aXRlbSBwb3M9IjEiIHR5cGU9ImNob2ljZSIgb3B0aW9uYWw9InRydWUiIGRlc2NyaXB0aW9uPSJCYXVk" \
  "cmF0ZSBjb2RlIiBpbmZvPSJodHRwOi8vd3d3LnZzY3Aub3JnL2RvY3MvdnNjcGQvZG9rdS5waHA/"                                       \
  "aWQ9bGV2ZWwxX2RyaXZlcl9jYW40dnNjcCNwYXJhbWV0ZXJfc3RyaW5nIj4KICAgICAgICAgICAgPGNob2ljZSB2YWx1ZT0iMCIgZGVzY3JpcHRpb2" \
  "4gPSAiMCAtIDExNTIwMCAoRGVmYXVsdCB2YWx1ZSkiIC8+"                                                                     \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjEiIGRlc2NyaXB0aW9uID0gIjEgLSAxMjgwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjMiIGRlc2NyaXB0aW9uID0gIjIgLSAyMzA0MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjQiIGRlc2NyaXB0aW9uID0gIjMgLSAyNTYwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjUiIGRlc2NyaXB0aW9uID0gIjQgLSA0NjA4MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjYiIGRlc2NyaXB0aW9uID0gIjUgLSA1MDAwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjciIGRlc2NyaXB0aW9uID0gIjYgLSA2MjUwMDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjgiIGRlc2NyaXB0aW9uID0gIjcgLSA5MjE2MDAiIC8+"                                   \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjkiIGRlc2NyaXB0aW9uID0gIjggLSAxMDAwMDAwIiAvPgogICAgICAgICAgICA8Y2hvaWNlIHZhbH" \
  "VlPSIwIiBkZXNjcmlwdGlvbiA9ICI5IC0gOTYwMCIgLz4KICAgICAgICAgICAgPGNob2ljZSB2YWx1ZT0iMTAiIGRlc2NyaXB0aW9uID0gIjEwIC0g" \
  "MTkyMDAiIC8+"                                                                                                       \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjExIiBkZXNjcmlwdGlvbiA9ICIxMSAtIDM4NDAwIiAvPgogICAgICAgICAgICA8Y2hvaWNlIHZhbH" \
  "VlPSIxMiIgZGVzY3JpcHRpb24gPSAiMTIgLSA1NzYwMCIgLz4KICAgICAgICA8L2l0ZW0+CiAgICA8L2l0ZW1zPgoJCiAgICA8ZmxhZ3M+"         \
  "CiAgICAgICAgPGJpdCBwb3M9IjAiIHdpZHRoPSIyIiB0eXBlPSJjaG9pY2UiIGRlc2NyaXB0aW9uPSIiIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcm" \
  "cvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiA+"                                         \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjAiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjEiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBsaXN0ZW4gbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjIiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+"                                                                                                                 \
  "CiAgICAgICAgICAgIDxjaG9pY2UgdmFsdWU9IjMiIGRlc2NyaXB0aW9uPSJPcGVuIENBTjRWU0NQIGludGVyZmFjZSBpbiBub3JtYWwgbW9kZS4iIC" \
  "8+CiAgICAgICAgPC9iaXQ+"                                                                                             \
  "CiAgICAgICAgPGJpdCBwb3M9IjIiIHdpZHRoPSIxIiB0eXBlPSJib29sIiBkZXNjcmlwdGlvbj0iSWYgc2V0IHRoZSBkcml2ZXIgd2lsbCBub3Qgc3" \
  "dpdGNoIHRvIFZTQ1AgbW9kZS4gVGhhdCBpcyBpdCBtdXN0IGJlIGluIFZTQ1AgbW9kZS4gT3BlbiB3aWxsIGJlIGZhc3Rlci4iIGluZm89Imh0dHA6" \
  "Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgICAgIDxiaXQgcG" \
  "9zPSIzIiB3aWR0aD0iMSIgdHlwZT0iYm9vbCIgZGVzY3JpcHRpb249IklmIHNldCB0aGUgZHJpdmVyIHdpbGwgd2FpdCBmb3IgYW4gQUNLIGZyb20g" \
  "dGhlIHBoeXNpY2FsIGRldmljZSBmb3IgZXZlcnkgc2VudCBmcmFtZS4gVGhpcyB3aWxsIHNsb3cgZG93biBzZW5kaW5nIGJ1dCBtYWtlIHRyYW5zbW" \
  "lzc2lvbiBpdCB2ZXJ5IHNlY3VyZS4iIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZlbDFfZHJpdmVy" \
  "X2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgICAgIDxiaXQgcG9zPSI0IiB3aWR0aD0iMSIgdHlwZT0iYm9vbCIgZGVzY3JpcHRpb249IklmIHNldCBlbm" \
  "FibGUgdGltZXN0YW1wLiBUaGUgdGltZXN0YW1wIHdpbGwgYmUgd3JpdHRlbiBieSB0aGUgaGFyZHdhcmUgaW5zdGVhZCBvZiB0aGUgZHJpdmVyLiIg" \
  "aW5mbz0iaHR0cDovL3d3dy52c2NwLm9yZy9kb2NzL3ZzY3BkL2Rva3UucGhwP2lkPWxldmVsMV9kcml2ZXJfY2FuNHZzY3AjZmxhZ3MiIC8+"       \
  "CiAgICAgICAgPGJpdCBwb3M9IjUiIHdpZHRoPSIxIiB0eXBlPSJib29sIiBkZXNjcmlwdGlvbj0iSWYgc2V0IGVuYWJsZSBoYXJkd2FyZSBoYW5kc2" \
  "hha2UuIiBpbmZvPSJodHRwOi8vd3d3LnZzY3Aub3JnL2RvY3MvdnNjcGQvZG9rdS5waHA/"                                             \
  "aWQ9bGV2ZWwxX2RyaXZlcl9jYW40dnNjcCNmbGFncyIgLz4KICAgICAgICA8Yml0IHBvcz0iNiIgd2lkdGg9IjEiIHR5cGU9ImJvb2wiIGRlc2NyaX" \
  "B0aW9uPSJJZiBzZXQgZW5hYmxlIHNvZnQgT3Blbi4iIGluZm89Imh0dHA6Ly93d3cudnNjcC5vcmcvZG9jcy92c2NwZC9kb2t1LnBocD9pZD1sZXZl" \
  "bDFfZHJpdmVyX2NhbjR2c2NwI2ZsYWdzIiAvPgogICAgPC9mbGFncz4KPC9jb25maWc+"
#endif

typedef struct {
  bool bWaitingForAckNack; // True if message is sent and waiting for ACK or NACK
  bool bAck;               // true if ACK is received, false if NACK
  uint8_t seq;             // Sequence number for frame
  uint8_t channel;         // Channel
} msgResponseInfoStruct;

//
// The command response structure
//

typedef struct {
  uint8_t op;           // Operation == frametype
  uint8_t seq;          // Sequence number
  uint8_t channel;      // Channel
  uint16_t sizePayload; // Size of payload as given in the frame header
  uint16_t lenPayload;  // Number of payload bytes actually received and stored
  uint8_t payload[512]; // Message payload
} cmdResponseMsg;

class CCan4VSCPObj {
public:
  /// Constructor
  CCan4VSCPObj();

  /// Destructor
  virtual ~CCan4VSCPObj();

  /*!
      Filter message

      @param pcanalMsg Pointer to CAN message
      @return True if message is accepted false if rejected
   */
  bool doFilter(canalMsg *pcanalMsg);

  /*!
      Set Filter
   */
  int setFilter(unsigned long filter);

  /*!
      Set Mask
   */
  int setMask(unsigned long mask);

  /*!
      Open/create the logfile

      @param pConfig	Configuration string
      @param flags 	bit 1 = 0 Append, bit 1 = 1 Rewrite
      @return True on success.
   */
  int open(const char *pConfig, unsigned long flags = 0);

  /*!
      Flush and close the log file
   */
  int close(void);

  /*!
      softOpen

      Reopen the channel in case of adapter being restarted while
      in operation. If power is broken for a can4vscp adapter it will be logically
      closed. From this side the serial channel will be open. softOpen
      do a logical open (in case no traffic is detected). This will keep
      the connection open even in this case where a restart of the host
      software otherwise was needed.

      @return CANAL return code. CANAL_ERROR_SUCCESS on success.
  */
  int softOpen();

  /*!
      Open the serial interface for communication with the CAN4VSCP adapter.

      @return CANAL return code. CANAL_ERROR_SUCCESS on success.
  */
  int OpenSerialInterface(void);

  /*!
      Set the speed of the host side serial port.

      @param code Baud rate code (VSCP_CAN4VSCP_BAUDRATE_...).
      @return true on success.
  */
  bool setHostBaudrate(uint8_t code);

  /*!
      Check that a CAN4VSCP adapter answers at the current host speed.

      @param tries Number of NOOP commands to try.
      @return true if the adapter answered.
  */
  bool probeAdapter(int tries);

  /*!
      Switch the serial link to the configured baud rate (m_nBaud).

      The adapter always starts at 115200 baud and does not save the
      rate. It acknowledges the baud rate configuration at the old rate
      and then switches, so the host port is switched after the ACK and
      the link is checked with a NOOP at the new rate.

      Must be called with the host port at the adapter's current rate.

      @return true if both sides now run at m_nBaud.
  */
  bool switchLinkBaudrate(void);

  /*!
      Get Interface statistics
      @param pCanalStatistics Pointer to CANAL statistics structure
      @return True on success.
   */
  int getStatistics(PCANALSTATISTICS pCanalStatistics);

  /*!
      Write a message out to the device (non blocking)
      @param pcanalMsg Pointer to CAN message
      @return True on success.
   */
  int writeMsg(canalMsg *pMsg);

  /*!
      Write a message out to the device (blocking)
      @param pcanalMsg Pointer to CAN message
      @return CANAL return code. CANAL_ERROR_SUCCESS on success.
   */
  int writeMsgBlocking(canalMsg *pMsg, uint32_t Timeout);

  /*!
      Read a message from the device
      @param pcanalMsg Pointer to CAN message
      @return True on success.
   */
  int readMsg(canalMsg *pMsg);

  /*!
      Read a message from the device (Blocking)
      @param pcanalMsg Pointer to CAN message
      @param timeout Timeout in milliseconds
      @return CANAL return code. CANAL_ERROR_SUCCESS on success.
   */
  int readMsgBlocking(canalMsg *pMsg, uint32_t timeout);

  /*!
      Check for data availability
      @return Number of packages in the queue
   */
  int dataAvailable(void);

  /*!
              Handle for receive event to know when to call readMsg
              @return Handle
   */
#ifdef WIN32

  HANDLE getReceiveHandle(void) { return m_receiveDataEvent; }
#endif

  /*!
      Get device status
      @param pCanalStatus Pointer to CANAL status structure
      @return True on success.
   */
  int getStatus(PCANALSTATUS pCanalStatus);

  /*!
      Get device capabilities
      Device capabilities are set in member variables
   */
  bool getDeviceCapabilities(void);

  /*!
      Send a command

      @param cmdcode Code for command
      @param data Pointer to data to send
      @param dataSize Size for datablock
      @return True on success.
   */
  bool sendCommand(uint8_t cmdcode, uint8_t *pParam = NULL, uint8_t size = 0);

  /*!
      Wait for a command response message

      @param pMsg Pointer to response message
      @param cmdcode Command to wait for reply from
      @param saveseq Sequence number when frame was sent.
      @param timeout Timeout in milliseconds
      @return True on success
   */
  bool wait4CommandResponse(cmdResponseMsg *pMsg, uint8_t cmdcode, uint8_t saveseq, uint32_t timeout);

  /*!
      Send command and wait for a response message

      @param cmdcode Code for command
      @param pMsg Pointer to response message
      @param timeout Timeout in milliseconds
      @return True on success
   */
  bool sendCommandWait(uint8_t cmdcode, uint8_t *pParam, uint8_t size, cmdResponseMsg *pMsg, uint32_t timeout);

  /*!
      Sent a configuration parameter in the device

      @param cmdcode Code for configuration parameter to set
      @param data Pointer to data to send
      @param dataSize Size for datablock
      @return True on success.
  */
  bool sendConfig(uint8_t codeConfig, uint8_t *pParam, uint8_t size);

  /*!
      Wait for a configuration response message

      @param pMsg Pointer to response message
      @param codeConfig Configuration code to wait for reply from
      @param saveseq Sequence number when frame was sent.
      @param timeout Timeout in milliseconds
      @return True on success
  */
  bool wait4ConfigResponse(cmdResponseMsg *pMsg, uint8_t codeConfig, uint8_t saveseq, uint32_t timeout);

  /*!
  Send command and wait for a response message

  @param codeConfig Code for configuration parameter
  @param pMsg Pointer to response message
  @param timeout Timeout in milliseconds
  @return True on success
  */
  bool sendConfigWait(uint8_t codeConfig, uint8_t *pParam, uint8_t size, cmdResponseMsg *pMsg, uint32_t timeout);

  /*!
      Send command on the serial channel

      @param buffer Contains data to send
      @param size Total number of bytes to send
      @return true on success
   */
  bool sendMsg(uint8_t *buffer, short size);

  /*!
      Check CRC for frame in buffer defined by
      content in m_bufferMsgRcv and with length
      m_lengthMsgRcv
   */
  bool checkCRC(void);

  /*!
      Send ACK
      \param seq Sequence number
   */
  void sendACK(uint8_t seq);

  /*!
      Send NACK
      \param seq Sequence number
   */
  void sendNACK(uint8_t seq);

  /*!
      Send NOOP frame
   */
  void sendNoopFrame(void);

  /*!
      Send Open Frame
      \mode is 0=Normal. 1=Listen, 2=Loopback, 3=Configuration
   */
  void sendOpenInterfaceFrame(uint8_t mode);

  /*!
      Send Close Interface frame
   */
  void sendCloseInterfaceFrame(void);

  /*!
      Add current frame in buffer to response queue
      \return true on success
   */
  bool addToResponseQueue(void);

  /*!
      Read serial data and feed to state machine
      @return true when a full frame is received.
   */
  bool serialData2StateMachine(void);

  /*!
      Do reading and interpret data
   */
  void readSerialData(void);

  /*!
      Parse the CANAL frame(s) in the payload of the received frame
      in m_bufferMsgRcv (CANAL, CANAL_TIMESTAMP, MULTI_FRAME_CANAL or
      MULTI_FRAME_CANAL_TIMESTAMP) and add them to the receive queue.
   */
  void receiveCanalPayload(void);

  /*!
      Check if the serial port is open. Comm (Linux) marks a closed
      port with fd == -1, and its isOpen() treats that as open, so the
      fd is checked here instead.
      @return true if the serial port is open.
   */
  bool isPortOpen(void)
  {
#ifdef WIN32
    return m_com.isOpen() ? true : false;
#else
    return (m_com.getFD() >= 0);
#endif
  }

  // Endianness functions

  int little_endian()
  {
    int x = 1;
    return *(char *) &x;
  };

  int big_endian() { return !little_endian(); };

private:


  /*!
      Cleanup the object, remove all nodes from lists and destroy mutexes and semaphores.

      This function is called internally by the destructor to ensure that all resources are properly released.
      It should not be called directly by user code.

      @internal
   */
  void cleanup();

public:
  /// Run flag
  std::atomic<bool> m_bRun;

  // Open flag
  std::atomic<bool> m_bOpen;

  // * * * Capabilities * * *
  vscp_serial_caps m_caps;

  /*!
      Max number of VSCP frames in
      multi frame payload
   */
  uint8_t m_capsMaxVscpFrames;

  /*!
      Max number of CANAL frames in
      multi frame payload.
   */
  uint8_t m_capsMaxCanalFrames;

  /*!
      Interface statistics
   */
  canalStatistics m_stat;

  /*!
      Interface status

      Bit 0  - TX Error Counter.
      Bit 1  - TX Error Counter.
      Bit 2  - TX Error Counter.
      Bit 3  - TX Error Counter.
      Bit 4  - TX Error Counter.
      Bit 5  - TX Error Counter.
      Bit 6  - TX Error Counter.
      Bit 7  - TX Error Counter.
      Bit 8  - RX Error Counter.
      Bit 9  - RX Error Counter.
      Bit 10 - RX Error Counter.
      Bit 11 - RX Error Counter.
      Bit 12 - RX Error Counter.
      Bit 13 - RX Error Counter.
      Bit 14 - RX Error Counter.
      Bit 15 - RX Error Counter.
      Bit 16 - Overflow.
      Bit 17 - RX Warning.
      Bit 18 - TX Warning.
      Bit 19 - TX bus passive.
      Bit 20 - RX bus passive..
      Bit 21 - Reserved.
      Bit 22 - Reserved.
      Bit 23 - Reserved.
      Bit 24 - Reserved.
      Bit 25 - Reserved.
      Bit 26 - Reserved.
      Bit 27 - Reserved.
      Bit 28 - Reserved.
      Bit 29 - Bus Passive.
      Bit 30 - Bus Warning status
      Bit 31 - Bus off status

   */
  canalStatus m_status;

  /*!
      Transmit queue

      This is the transmit queue for messages going out to the
      device
   */
  DoubleLinkedList m_transmitList;

  /*!
      Receive queue

      This is the receive queue for messages going in to the
      device
   */
  DoubleLinkedList m_receiveList;

  /*!
      Response queue

      This is the receive queue for command response messages
   */
  DoubleLinkedList m_responseList;

  /*!
      Holds info about the message that is in transmit and
      is awaiting a response from a remote board.
  */
  msgResponseInfoStruct msgResponseInfo;

  /*!
      Thread id Receive
   */
#ifdef WIN32
  HANDLE m_hThreadReceive;
#else
  pthread_t m_threadIdReceive;
#endif

  /*!
      Thread id Transmit
   */
#ifdef WIN32
  HANDLE m_hThreadTransmit;
#else
  pthread_t m_threadIdTransmit;
#endif

  /*!
      Mutex for device.
   */
#ifdef WIN32
  HANDLE m_can4vscpMutex;
#else
  pthread_mutex_t m_can4vscpMutex;
#endif

#ifdef WIN32
  HANDLE m_receiveDataEvent;     // GS
  HANDLE m_transmitDataPutEvent; // GS
  HANDLE m_transmitDataGetEvent; // GS
  HANDLE m_transmitAckNackEvent; // Set when ACK/NACK is received for message
#else
  vscp_sem_t m_receiveDataSem;
  vscp_sem_t m_transmitDataPutSem;
  vscp_sem_t m_transmitDataGetSem;
  vscp_sem_t m_transmitAckNackSem; // Set when ACK/NACK is received for message
#endif

  /*!
      Mutex that protect receive queue.
   */
#ifdef WIN32
  HANDLE m_receiveMutex;
#else
  pthread_mutex_t m_receiveMutex;
#endif

  /*!
      Mutex that protect transmit queue.
   */
#ifdef WIN32
  HANDLE m_transmitMutex;
#else
  pthread_mutex_t m_transmitMutex;
#endif

  /*!
      Mutex that protect command response queue.
   */
#ifdef WIN32
  HANDLE m_responseMutex;
#else
  pthread_mutex_t m_responseMutex;
#endif

  /*!
  Filter for outgoing messages

  mask bit n | filter bit n | msg id bit | result
  ===========================================================
      0              X              X        Accept
      1              0              0        Accept
      1              0              1        Reject
      1              1              0        Reject
      1              1              1        Accept

  Formula is !( ( filter \EEd ) & mask )
   */
  uint32_t m_filter;

  /*!
      Mask for outgoing messages
   */
  uint32_t m_mask;

  ///////////////////////////////////////////////////////////////////////////
  //            * * * * *  CAN4VSCP specific * * * * *
  ///////////////////////////////////////////////////////////////////////////

  /*!
      flags
   */
  uint32_t m_initFlag;

  /*!
      Be strict and halt on all errors if bit 7
      of initflags is set.
  */
  bool m_bStrict;


#ifdef WIN32
  CComm m_com;
#else
  Comm m_com;

  int m_sfd;

#endif

  /*!
      Serial device name for the CAN4VSCP interface
   */
  char m_deviceName[PATH_MAX];

#ifdef WIN32
  /*!
      COM port number for the CAN4VSCP interface (1 = COM1)
   */
  int m_nComPort;
#endif

  /*!
      Configured baudrate code (VSCP_CAN4VSCP_BAUDRATE_...) for the serial link
  */
  uint8_t m_nBaud;

  /*!
      Logger for this driver instance. Replaced in open() according to
      the configuration; only used by the worker threads after that.
   */
  std::shared_ptr<spdlog::logger> m_log;

  /*!
      Decoder for the incoming byte stream. Destuffed frames are put
      in m_bufferMsgRcv.
   */
  vscp_can4vscp_decoder_t m_decoder;

  /*!
      General receive buffer
   */
  uint8_t m_bufferRx[0x10000];

  /*!
      Message receive buffer
   */
  uint8_t m_bufferMsgRcv[5120];

  /*!
      Current length for received message
   */
  uint16_t m_lengthMsgRcv;

  /*!
      Sequence number
      This number is increased for every frame sent.
   */
  uint8_t m_sequencyno;

  /*!
      Transmit queue handle
   */
  uint16_t m_hTxQue;

  /*!
      Receive queue handle
   */
  uint16_t m_hRxQue;

  /*!
      Activity timer
      Is zero if events received
  */
  std::atomic<uint32_t> m_activity;
};

#endif // !defined(CAN4VSCPDRV_H__6F5CD90E_ACF7_459A_9ACB_849A57595639__INCLUDED_)
