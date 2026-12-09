// can4vscp-serial-speed.h:
//
// Set the speed of an open serial port to any baud rate, including the
// non standard CAN4VSCP rates (128000, 256000, 625000 ...) that termios
// B-constants do not cover.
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

#if !defined(CAN4VSCP_SERIAL_SPEED_H__INCLUDED_)
#define CAN4VSCP_SERIAL_SPEED_H__INCLUDED_

#include <stdint.h>

#ifdef WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
typedef HANDLE can4vscp_port_t;
#else
typedef int can4vscp_port_t;
#endif

/*!
    Set input and output speed of an open serial port.

    @param port Open serial port (file descriptor or Windows handle).
    @param baudrate Baud rate in bits per second, e.g. 460800.
    @return true on success.
*/
bool
can4vscp_setSerialSpeed(can4vscp_port_t port, uint32_t baudrate);

/*!
    Get the output speed of an open serial port.

    @param port Open serial port (file descriptor or Windows handle).
    @param pBaudrate Receives the baud rate in bits per second.
    @return true on success.
*/
bool
can4vscp_getSerialSpeed(can4vscp_port_t port, uint32_t *pBaudrate);

#endif // CAN4VSCP_SERIAL_SPEED_H__INCLUDED_
