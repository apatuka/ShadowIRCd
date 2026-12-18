/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/*
 *  shadowircd: an advanced Internet Relay Chat Daemon(ircd).
 *  s_bsd_windows.c: Winsock socket table and WSAPoll event loop
 *
 *  Copyright (C) 2004, 2005 William Pitcock <nenolod@nenolod.net>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307
 *  USA
 *
 *  $Id: s_bsd_windows.c 209 2005-04-17 17:40:30Z nenolod $
 */

#include "stdinc.h"
#include "s_bsd.h"
#include "ircd.h"
#include "s_log.h"

/* SOCKET is pointer-sized, not a small Unix descriptor. Keep the daemon's
 * indices stable across callbacks without mixing in CRT file descriptors. */
static SOCKET sockets[HARD_FDLIMIT];
static unsigned long socket_generation[HARD_FDLIMIT];

int
win_socket_errno(int error)
{
	switch(error)
	{
	case WSAEWOULDBLOCK: return EWOULDBLOCK;
	case WSAEINPROGRESS: return EINPROGRESS;
	case WSAEALREADY: return EALREADY;
	case WSAEISCONN: return EISCONN;
	case WSAEINTR: return EINTR;
	case WSAEMFILE: return EMFILE;
	case WSAENOTSOCK: return EBADF;
	case WSAEINVAL: return EINVAL;
	case WSAEACCES: return EACCES;
	case WSAEADDRINUSE: return EADDRINUSE;
	case WSAEADDRNOTAVAIL: return EADDRNOTAVAIL;
	case WSAECONNREFUSED: return ECONNREFUSED;
	case WSAECONNRESET: return ECONNRESET;
	case WSAECONNABORTED: return ECONNABORTED;
	case WSAENOTCONN: return ENOTCONN;
	case WSAETIMEDOUT: return ETIMEDOUT;
	case WSAEHOSTUNREACH: return EHOSTUNREACH;
	case WSAENETUNREACH: return ENETUNREACH;
	default: return EIO;
	}
}

int
win_socket_result(int result)
{
	if(result == SOCKET_ERROR)
		errno = win_socket_errno(WSAGetLastError());
	return result;
}

int
win_socket_index(SOCKET handle)
{
	int fd;
	if(handle == INVALID_SOCKET)
		return win_socket_result(SOCKET_ERROR);

	for(fd = LOWEST_SAFE_FD; fd < HARD_FDLIMIT; fd++)
	{
		if(sockets[fd] == INVALID_SOCKET)
		{
			sockets[fd] = handle;
			socket_generation[fd]++;
			return fd;
		}
	}

	closesocket(handle);
	errno = EMFILE;
	return -1;
}

SOCKET
win_socket_handle(int fd)
{
	assert(fd >= 0 && fd < HARD_FDLIMIT);
	return sockets[fd];
}

void
win_socket_close(int fd)
{
	closesocket(win_socket_handle(fd));
	sockets[fd] = INVALID_SOCKET;
}

static void
stop_winsock(void)
{
	WSACleanup();
}

void
init_netio(void)
{
	WSADATA data;
	int fd;
	int error = WSAStartup(MAKEWORD(2, 2), &data);
	if(error != 0)
	{
		fprintf(stderr, "WSAStartup failed (%d)\n", error);
		exit(EXIT_FAILURE);
	}
	atexit(stop_winsock);
	for(fd = 0; fd < HARD_FDLIMIT; fd++)
		sockets[fd] = INVALID_SOCKET;
}

void
comm_setselect(int fd, fdlist_t list, unsigned int type, PF *handler,
	       void *client_data, time_t timeout)
{
	fde_t *F = &fd_table[fd];
	assert(F->flags.open);
	F->list = list;
	if(type & COMM_SELECT_READ)
	{
		F->read_handler = handler;
		F->read_data = client_data;
	}
	if(type & COMM_SELECT_WRITE)
	{
		F->write_handler = handler;
		F->write_data = client_data;
	}
	if(timeout)
		F->timeout = CurrentTime + timeout / 1000;
}

void
comm_select(unsigned long delay)
{
	static WSAPOLLFD pollfds[HARD_FDLIMIT];
	static int indices[HARD_FDLIMIT];
	static unsigned long snapshot[HARD_FDLIMIT];
	int fd, i, count = 0, ready;

	for(fd = LOWEST_SAFE_FD; fd <= highest_fd; fd++)
	{
		fde_t *F = &fd_table[fd];
		if(!F->flags.open || (!F->read_handler && !F->write_handler))
			continue;
		indices[count] = fd;
		snapshot[count] = socket_generation[fd];
		pollfds[count].fd = sockets[fd];
		pollfds[count].events = (F->read_handler ? POLLRDNORM : 0) |
					 (F->write_handler ? POLLWRNORM : 0);
		pollfds[count].revents = 0;
		count++;
	}

	if(count == 0)
	{
		Sleep(delay);
		set_time();
		return;
	}
	ready = WSAPoll(pollfds, count, (int)delay);
	if(ready == SOCKET_ERROR)
	{
		ilog(L_ERROR, "WSAPoll failed (%d)", WSAGetLastError());
		Sleep(delay);
	}
	set_time();

	for(i = 0; i < count && ready > 0; i++)
	{
		short events = pollfds[i].revents;
		const short errors = POLLHUP | POLLERR | POLLNVAL;
		PF *handler;
		fde_t *F;
		if(!events)
			continue;
		ready--;
		fd = indices[i];
		F = &fd_table[fd];
		/* An earlier callback can close a socket and reuse its slot. */
		if(!F->flags.open || snapshot[i] != socket_generation[fd])
			continue;
		if((events & (POLLRDNORM | errors)) && F->read_handler)
		{
			handler = F->read_handler;
			F->read_handler = NULL;
			handler(fd, F->read_data);
		}
		if(F->flags.open && snapshot[i] == socket_generation[fd] &&
		   (events & (POLLWRNORM | errors)) && F->write_handler)
		{
			handler = F->write_handler;
			F->write_handler = NULL;
			handler(fd, F->write_data);
		}
	}
}
