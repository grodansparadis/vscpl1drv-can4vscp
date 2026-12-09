// can4vscp-serial-speed.cpp:
//
// Set the speed of an open serial port to any baud rate.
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
// Linux uses termios2 with BOTHER so that any rate can be set. That
// interface lives in <asm/termbits.h>, which can not be combined with
// <termios.h>, so this file must not include <termios.h> on Linux.
//

#include "can4vscp-serial-speed.h"

#include <string.h>

#if defined(WIN32)

///////////////////////////////////////////////////////////////////////////////
// Windows
//

bool
can4vscp_setSerialSpeed(can4vscp_port_t port, uint32_t baudrate)
{
  DCB dcb;
  memset(&dcb, 0, sizeof(dcb));
  dcb.DCBlength = sizeof(dcb);

  if (!GetCommState(port, &dcb)) {
    return false;
  }
  dcb.BaudRate = baudrate;
  return (FALSE != SetCommState(port, &dcb));
}

bool
can4vscp_getSerialSpeed(can4vscp_port_t port, uint32_t *pBaudrate)
{
  DCB dcb;
  memset(&dcb, 0, sizeof(dcb));
  dcb.DCBlength = sizeof(dcb);

  if ((NULL == pBaudrate) || !GetCommState(port, &dcb)) {
    return false;
  }
  *pBaudrate = dcb.BaudRate;
  return true;
}

#elif defined(__linux__)

///////////////////////////////////////////////////////////////////////////////
// Linux
//

#include <asm/termbits.h>
#include <stddef.h>
#include <sys/ioctl.h>

bool
can4vscp_setSerialSpeed(can4vscp_port_t port, uint32_t baudrate)
{
  struct termios2 tio;

  if (0 != ioctl(port, TCGETS2, &tio)) {
    return false;
  }

  tio.c_cflag &= ~CBAUD;
  tio.c_cflag |= BOTHER;
  tio.c_ispeed = baudrate;
  tio.c_ospeed = baudrate;

  // Use the output speed for input too
  tio.c_cflag &= ~(CBAUD << IBSHIFT);
  tio.c_cflag |= (BOTHER << IBSHIFT);

  return (0 == ioctl(port, TCSETS2, &tio));
}

bool
can4vscp_getSerialSpeed(can4vscp_port_t port, uint32_t *pBaudrate)
{
  struct termios2 tio;

  if ((NULL == pBaudrate) || (0 != ioctl(port, TCGETS2, &tio))) {
    return false;
  }
  *pBaudrate = tio.c_ospeed;
  return true;
}

#else

///////////////////////////////////////////////////////////////////////////////
// macOS and other POSIX systems
//

#include <stddef.h>
#include <sys/ioctl.h>
#include <termios.h>
#ifdef __APPLE__
#include <IOKit/serial/ioss.h>
#endif

bool
can4vscp_setSerialSpeed(can4vscp_port_t port, uint32_t baudrate)
{
#ifdef __APPLE__
  // IOSSIOSPEED takes any rate the serial driver supports
  speed_t speed = (speed_t) baudrate;
  return (-1 != ioctl(port, IOSSIOSPEED, &speed));
#else
  struct termios tio;
  if (0 != tcgetattr(port, &tio)) {
    return false;
  }
  if ((0 != cfsetispeed(&tio, (speed_t) baudrate)) || (0 != cfsetospeed(&tio, (speed_t) baudrate))) {
    return false;
  }
  return (0 == tcsetattr(port, TCSANOW, &tio));
#endif
}

bool
can4vscp_getSerialSpeed(can4vscp_port_t port, uint32_t *pBaudrate)
{
  struct termios tio;

  if ((NULL == pBaudrate) || (0 != tcgetattr(port, &tio))) {
    return false;
  }
  *pBaudrate = (uint32_t) cfgetospeed(&tio);
  return true;
}

#endif
