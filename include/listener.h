/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/*
 *  shadowircd: an advanced Internet Relay Chat Daemon(ircd).
 *  listener.h: A header for the listener code.
 *
 *  Copyright (C) 2002 by the past and present ircd coders, and others.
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
 *  $Id: listener.h 238 2005-04-21 04:45:09Z nenolod $
 */

#ifndef INCLUDED_listener_h
#define INCLUDED_listener_h

#include "ircd_defs.h"  
#include "tools.h"
struct Client;

#define LISTENER_HINT_NONE	0
#define LISTENER_HINT_SSL	1
#define LISTENER_HINT_NOHEADERS	2

struct Listener
{
  dlink_node	   listener_node;      /* list node pointer */
  const char*      name;               /* listener name */
  int              fd;                 /* file descriptor */
  int              port;               /* listener IP port */
  int              ref_count;          /* number of connection references */
  int              active;             /* current state of listener */
  int              index;              /* index into poll array */
  time_t           last_accept;        /* last time listener accepted */
  struct irc_ssaddr addr;              /* virtual address or INADDR_ANY */
  struct DNSQuery   *dns_query;
  char              vhost[HOSTLEN + 1]; /* virtual name of listener */
  int               selected; /* 1 reused, 2 newly bound */
  int               hints;
};

extern void finish_listeners(int commit);
extern int add_listener(int port, const char *vaddr_ip, int is_ssl);
extern void close_listeners(void);
extern const char *get_listener_name(const struct Listener *listener);
extern void show_ports(struct Client *source_p);
extern void free_listener(struct Listener *);
#endif /* INCLUDED_listener_h */
