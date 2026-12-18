/*
 *  shadowircd: an advanced IRC daemon
 *  ircd-ratbox: an advanced Internet Relay Chat Daemon(ircd).
 *  m_etrace.c: Gives local opers a trace output with added info.
 *
 *  Copyright (C) 2005 shadowircd development team
 *  Copyright (C) 2002 ircd-ratbox development team
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are
 *  met:
 *
 *  1.Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *  2.Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *  3.The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 *  IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 *  WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 *  DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 *  INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 *  (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 *  SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 *  HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 *  STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 *  IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 *
 *  $Id: etrace.c 191 2005-04-11 19:35:42Z nenolod $
 */

#include "stdinc.h"
#include "handlers.h"
#include "hook.h"
#include "client.h"
#include "hash.h"
#include "common.h"
#include "hash.h"
#include "irc_string.h"
#include "ircd.h"
#include "irc_res.h"
#include "irc_getnameinfo.h"
#include "numeric.h"
#include "fdlist.h"
#include "s_bsd.h"
#include "s_serv.h"
#include "s_conf.h"
#include "send.h"
#include "msg.h"
#include "parse.h"
#include "modules.h"

static void m_etrace(struct Client *, struct Client *, int, char **);
static void do_etrace(struct Client *, struct Client *);
static void do_etrace_full(struct Client *);

struct Message etrace_msgtab = {
	"ETRACE", 0, 0, 0, 0, MFLG_SLOW, 0,
	{m_unregistered, m_not_oper, m_ignore, m_etrace, m_etrace}
};

#ifndef STATIC_MODULES
void
_modinit(void)
{
	mod_add_cmd(&etrace_msgtab);
}

void
_moddeinit(void)
{
	mod_del_cmd(&etrace_msgtab);
}
const char *_version = "$Revision: 191 $";
#endif

/*
 * m_etrace
 *      parv[0] = sender prefix
 *      parv[1] = servername
 */
static void
m_etrace(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	if (parv[1] != NULL)
	{
		struct Client *target_p;
		if ((target_p = find_client(parv[1])) != NULL)
		{
			if (MyClient(target_p))
				do_etrace (source_p, target_p);
			else
				sendto_one (target_p, ":%s ENCAP %s ETRACE %s",
						source_p->name, target_p->user->server->name,
						parv[1]);
		}
		else
		{
			/* It may be a pattern. i.e. ETRACE neno* for nenolod, nenotopia */
			dlink_node *ptr;

			DLINK_FOREACH(ptr, local_client_list.head)
			{
				target_p = ptr->data;

				if (match(parv[1], target_p->name))
					do_etrace(source_p, target_p);
			}

			sendto_server (NULL, PROTO_NUL, PROTO_CUR, ":%s ENCAP * ETRACE %s",
						source_p->name, parv[1]);
		}
	} else
		do_etrace_full(source_p);
}


/*
 * do_etrace_full: calls do_etrace() on all local clients
 */
static void
do_etrace_full(struct Client *source_p)
{
	struct Client *target_p;
	dlink_node *ptr;

	if(!IsClient(source_p))
		return;

	/* report all direct connections */
	DLINK_FOREACH(ptr, local_client_list.head)
	{
		target_p = ptr->data;
		do_etrace(source_p, target_p);
	}
}

/*
 * do_etrace: does an etrace on someone.
 */
static void
do_etrace(struct Client *source_p, struct Client *target_p)
{
	char ip[HOSTIPLEN];
	const char *ip_ptr;

	irc_getnameinfo((struct sockaddr *) &target_p->localClient->ip,
			target_p->localClient->ip.ss_len, ip, HOSTIPLEN, NULL, 0,
			NI_NUMERICHOST);

	ip_ptr = ip;

	sendto_one(source_p, form_str(RPL_ETRACE),
		   me.name, source_p->name,
		   IsOper(target_p) ? "Oper" : "User",
		   target_p->name, target_p->username, target_p->host,
		   ip_ptr, target_p->info);
}

