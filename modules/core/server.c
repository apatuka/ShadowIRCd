/*
 *  ircd-hybrid: an advanced Internet Relay Chat Daemon(ircd).
 *  m_server.c: Introduces a server.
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
 *  $Id: server.c 191 2005-04-11 19:35:42Z nenolod $
 */

#include "stdinc.h"
#include "anope.h"
#include "tools.h"
#include "handlers.h"		/* m_server prototype */
#include "client.h"		/* client struct */
#include "common.h"		/* TRUE bleah */
#include "event.h"
#include "hash.h"		/* add_to_client_hash_table */
#include "irc_string.h"
#include "ircd.h"		/* me */
#include "list.h"		/* make_server */
#include "numeric.h"		/* ERR_xxx */
#include "s_conf.h"		/* struct AccessItem */
#include "s_log.h"		/* log level defines */
#include "s_serv.h"		/* server_estab, check_server, my_name_for_link */
#include "s_stats.h"		/* ServerStats */
#include "send.h"		/* sendto_one */
#include "motd.h"
#include "msg.h"
#include "parse.h"
#include "modules.h"
#include "patchlevel.h"

static void mr_server(struct Client *, struct Client *, int, char **);
static void ms_server(struct Client *, struct Client *, int, char **);
static void ms_sid(struct Client *, struct Client *, int, char **);

static int bogus_host(char *host);
static void set_server_gecos(struct Client *, char *);
static struct Client *server_exists(char *);

struct Message server_msgtab = {
	"SERVER", 0, 0, 4, 0, MFLG_SLOW | MFLG_UNREG, 0,
	{mr_server, m_registered, ms_server, m_registered, m_ignore}
};

struct Message sid_msgtab = {
	"SID", 0, 0, 5, 0, MFLG_SLOW, 0,
	{m_error, m_ignore, ms_sid, m_ignore, m_ignore}
};

#ifndef STATIC_MODULES
void
_modinit(void)
{
	mod_add_cmd(&server_msgtab);
	mod_add_cmd(&sid_msgtab);
}

void
_moddeinit(void)
{
	mod_del_cmd(&server_msgtab);
	mod_del_cmd(&sid_msgtab);
}

const char *_version = "$Revision: 191 $";
const char *_desc = "Used in server to server communications.";
#endif


/* mr_server()
 *  parv[0] = sender prefix
 *  parv[1] = servername
 *  parv[2] = serverinfo/hopcount
 *  parv[3] = use ziplinks
 *  parv[4] = serverinfo or protocol version
 *  parv[5] = serverinfo
 */
static void
mr_server(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	char info[REALLEN + 1];
	char *name;
	struct Client *target_p;
	int hop;
	int protover = 0;
	int ziplink = 0;

	if(parc < 4)
	{
		sendto_one(client_p, "ERROR :No servername");
		exit_client(client_p, client_p, client_p, "Wrong number of args");
		return;
	}

	if (anope_handshake(client_p, parc, parv))
	{
		name = parv[1];
		hop = 1;
		protover = PROTO_CUR;
		strlcpy(info, parv[parc - 1], sizeof(info));
	}
	else if(parc == 6)
	{
		strlcpy(info, parv[5], sizeof(info));
		ziplink = 1;
		protover = atoi(parv[3]);
		hop = atoi(parv[2]);
		name = parv[1];
	}

	else if(parc == 5)
	{
		strlcpy(info, parv[4], sizeof(info));
		ziplink = 0;
		protover = atoi(parv[3]);
		hop = atoi(parv[2]);
		name = parv[1];
	}

	else if(parc == 4)
	{
		strlcpy(info, parv[3], sizeof(info));
		ziplink = 0;
		protover = 0;
		hop = atoi(parv[2]);
		name = parv[1];
		if (ConfigFileEntry.allow_old_protocol)
			protover = HasID(client_p) ? PROTO_CUR : PROTO_MIN;
	}

	/* Reject a server if it is not within valid protocol version */
	if(protover < PROTO_MIN)
	{
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s dropped, protocol %d is not current enough",
				     get_client_name(client_p, HIDE_IP), protover);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s dropped, protocol %d is not current enough",
				     get_client_name(client_p, MASK_IP), protover);
		exit_client(client_p, client_p, client_p, "Outdated Protocol Version");
		return;
	}

	if(protover > PROTO_CUR)
	{
		sendto_realops_flags(UMODE_ALL, L_ADMIN, "Link %s dropped, protocol %d is invalid",
				     get_client_name(client_p, HIDE_IP), protover);
		sendto_realops_flags(UMODE_ALL, L_OPER, "Link %s dropped, protocol %d is invalid",
				     get_client_name(client_p, MASK_IP), protover);
		exit_client(client_p, client_p, client_p, "Invalid Protocol Version");
		return;
	}

	if(bogus_host(name))
	{
		exit_client(client_p, client_p, client_p, "Bogus server name");
		return;
	}

	/* Now we just have to call check_server and everything should
	 * be check for us... -A1kmm.
	 */
	switch (check_server(name, client_p, CHECK_SERVER_NOCRYPTLINK))
	{
	case -1:
		if(ConfigFileEntry.warn_no_nline)
		{
			sendto_realops_flags(UMODE_ALL, L_ADMIN,
					     "Unauthorized server connection attempt from %s: No entry for "
					     "servername %s", get_client_name(client_p, HIDE_IP),
					     name);

			sendto_realops_flags(UMODE_ALL, L_OPER,
					     "Unauthorized server connection attempt from %s: No entry for "
					     "servername %s", get_client_name(client_p, MASK_IP),
					     name);
		}

		exit_client(client_p, client_p, client_p, "Invalid servername.");
		return;
		/* NOT REACHED */
		break;

	case -2:
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Unauthorized server connection attempt from %s: Bad password "
				     "for server %s", get_client_name(client_p, HIDE_IP), name);

		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Unauthorized server connection attempt from %s: Bad password "
				     "for server %s", get_client_name(client_p, MASK_IP), name);

		exit_client(client_p, client_p, client_p, "Invalid password.");
		return;
		/* NOT REACHED */
		break;

	case -3:
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Unauthorized server connection attempt from %s: Invalid host "
				     "for server %s", get_client_name(client_p, HIDE_IP), name);

		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Unauthorized server connection attempt from %s: Invalid host "
				     "for server %s", get_client_name(client_p, MASK_IP), name);

		exit_client(client_p, client_p, client_p, "Invalid host.");
		return;
		/* NOT REACHED */
		break;

		/* servername is > HOSTLEN */
	case -4:
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Invalid servername %s from %s",
				     name, get_client_name(client_p, HIDE_IP));
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Invalid servername %s from %s",
				     name, get_client_name(client_p, MASK_IP));

		exit_client(client_p, client_p, client_p, "Invalid servername.");
		return;
		/* NOT REACHED */
		break;
	}

	if((target_p = server_exists(name)) && target_p != client_p)
	{
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Attempt to re-introduce server %s from %s",
				     name, get_client_name(client_p, HIDE_IP));
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Attempt to re-introduce server %s from %s",
				     name, get_client_name(client_p, MASK_IP));
		sendto_one(client_p, "ERROR :Server already exists.");
		exit_client(client_p, client_p, client_p, "Server Exists");
		return;
	}

	/* if we are connecting (Handshake), we already have the name from the
	 * connect{} block in client_p->name
	 */
	strlcpy(client_p->name, name, sizeof(client_p->name));
	set_server_gecos(client_p, info);
	client_p->hopcount = hop;
	client_p->protocol = protover;
	client_p->ziplink = ziplink;
	server_estab(client_p);
}

/* ms_server()
 *  parv[0] = sender prefix
 *  parv[1] = servername
 *  parv[2] = serverinfo/hopcount
 *  parv[3] = serverinfo
 */
static void
ms_server(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	char info[REALLEN + 1];
	char *name;
	struct Client *target_p;
	struct Client *bclient_p;
	struct ConfItem *conf;
	struct MatchItem *match_item;
	int hop;
	int hlined = 0;
	int llined = 0;
	dlink_node *ptr;

	/* Just to be sure -A1kmm. */
	if(!IsServer(source_p))
		return;

	if(parc < 4)
	{
		sendto_one(client_p, "ERROR :No servername");
		return;
	}

	name = parv[1];
	hop = atoi(parv[2]);
	strlcpy(info, parv[3], sizeof(info));

	if((target_p = server_exists(name)))
	{
		/* This link is trying feed me a server that I already have
		 * access through another path -- multiple paths not accepted
		 * currently, kill this link immediately!!
		 *
		 * Rather than KILL the link which introduced it, KILL the
		 * youngest of the two links. -avalon
		 *
		 * I think that we should exit the link itself, not the introducer,
		 * and we should always exit the most recently received(i.e. the
		 * one we are receiving this SERVER for. -A1kmm
		 *
		 * You *cant* do this, if you link somewhere, it bursts you a server
		 * that already exists, then sends you a client burst, you squit the
		 * server, but you keep getting the burst of clients on a server that
		 * doesnt exist, although ircd can handle it, its not a realistic
		 * solution.. --fl_ 
		 */
		/* It is behind a host-masked server. Completely ignore the
		 * server message(don't propagate or we will delink from whoever
		 * we propagate to). -A1kmm
		 */
		if(irccmp(target_p->name, name) && target_p->from == client_p)
			return;

		sendto_one(client_p, "ERROR :Server %s already exists", name);
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s cancelled, server %s already exists",
				     get_client_name(client_p, SHOW_IP), name);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s cancelled, server %s already exists",
				     client_p->name, name);
		exit_client(client_p, client_p, &me, "Server Exists");
		return;
	}

	/* User nicks never have '.' in them and server names
	 * must always have '.' in them.
	 */
	if(strchr(name, '.') == NULL)
	{
		/* Server trying to use the same name as a person. Would
		 * cause a fair bit of confusion. Enough to make it hellish
		 * for a while and servers to send stuff to the wrong place.
		 */
		sendto_one(client_p, "ERROR :Nickname %s already exists!", name);
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s cancelled: Server/nick collision on %s",
				     /* inpath */ get_client_name(client_p, HIDE_IP), name);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s cancelled: Server/nick collision on %s",
				     get_client_name(client_p, MASK_IP), name);
		exit_client(client_p, client_p, client_p, "Nick as Server");
		return;
	}

	/* Server is informing about a new server behind
	 * this link. Create REMOTE server structure,
	 * add it to list and propagate word to my other
	 * server links...
	 */
	if(parc == 1 || info[0] == '\0')
	{
		sendto_one(client_p, "ERROR :No server info specified for %s", name);
		return;
	}

	/* See if the newly found server is behind a guaranteed
	 * leaf. If so, close the link.
	 */
	DLINK_FOREACH(ptr, leaf_items.head)
	{
		conf = ptr->data;

		if(match(conf->name, client_p->name))
		{
			match_item = (struct MatchItem *) map_to_conf(conf);
			if(match(match_item->host, name))
				llined++;
		}
	}

	DLINK_FOREACH(ptr, hub_items.head)
	{
		conf = ptr->data;

		if(match(conf->name, client_p->name))
		{
			match_item = (struct MatchItem *) map_to_conf(conf);

			if(match(match_item->host, name))
				hlined++;
		}
	}

	/* Ok, this way this works is
	 *
	 * A server can have a CONF_HUB allowing it to introduce servers
	 * behind it.
	 *
	 * connect {
	 *            name = "irc.bighub.net";
	 *            hub_mask="*";
	 *            ...
	 * 
	 * That would allow "irc.bighub.net" to introduce anything it wanted..
	 *
	 * However
	 *
	 * connect {
	 *            name = "irc.somehub.fi";
	 *            hub_mask="*";
	 *            leaf_mask="*.edu";
	 *...
	 * Would allow this server in finland to hub anything but
	 * .edu's
	 */

	/* Ok, check client_p can hub the new server, and make sure it's not a LL */
	if(!hlined)
	{
		/* OOOPs nope can't HUB */
		sendto_realops_flags(UMODE_ALL, L_ADMIN, "Non-Hub link %s introduced %s.",
				     get_client_name(client_p, HIDE_IP), name);
		sendto_realops_flags(UMODE_ALL, L_OPER, "Non-Hub link %s introduced %s.",
				     get_client_name(client_p, MASK_IP), name);
		exit_client(NULL, source_p, &me, "No matching hub_mask.");
		return;
	}

	/* Check for the new server being leafed behind this HUB */
	if(llined)
	{
		/* OOOPs nope can't HUB this leaf */
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s introduced leafed server %s.",
				     get_client_name(client_p, HIDE_IP), name);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s introduced leafed server %s.", client_p->name, name);
		/* If it is new, we are probably misconfigured, so split the
		 * non-hub server introducing this. Otherwise, split the new
		 * server. -A1kmm.
		 */
		/* wastes too much bandwidth, generates too many errors on
		 * larger networks, dont bother. --fl_
		 */
		exit_client(NULL, client_p, &me, "Leafed Server.");
		return;
	}

	if(strlen(name) > HOSTLEN)
	{
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s introduced server with invalid servername %s",
				     get_client_name(client_p, HIDE_IP), name);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s introduced server with invalid servername %s",
				     client_p->name, name);
		exit_client(NULL, client_p, &me, "Invalid servername introduced.");
		return;
	}

	target_p = make_client(client_p);
	make_server(target_p);
	target_p->hopcount = hop;

	strlcpy(target_p->name, name, sizeof(target_p->name));

	set_server_gecos(target_p, info);

	strlcpy(target_p->serv->up, source_p->name, sizeof(target_p->serv->up));
	target_p->servptr = source_p;

	SetServer(target_p);

	dlinkAdd(target_p, &target_p->node, &global_client_list);
	dlinkAddTail(target_p, make_dlink_node(), &global_serv_list);

	hash_add_client(target_p);
	dlinkAdd(target_p, &target_p->lnode, &target_p->servptr->serv->servers);

	/* Old sendto_serv_but_one() call removed because we now
	 * need to send different names to different servers
	 * (domain name matching)
	 */
	DLINK_FOREACH(ptr, serv_list.head)
	{
		bclient_p = ptr->data;

		if(bclient_p == client_p)
			continue;

		if((conf = bclient_p->serv->sconf) == NULL)
		{
			sendto_realops_flags(UMODE_ALL, L_ADMIN,
					     "Lost connect{} block for %s on %s. Closing",
					     get_client_name(client_p, HIDE_IP), name);
			sendto_realops_flags(UMODE_ALL, L_OPER,
					     "Lost connect{} block for %s on %s. Closing",
					     get_client_name(client_p, MASK_IP), name);
			exit_client(client_p, client_p, client_p, "Lost connect{} block");
			return;
		}

		if(match(my_name_for_link(conf), target_p->name))
			continue;

		sendto_one(bclient_p, ":%s SERVER %s %d :%s%s",
			   ID_or_name(source_p, bclient_p), target_p->name, hop + 1,
			   IsHidden(target_p) ? "(H) " : "", target_p->info);
	}

	sendto_realops_flags(UMODE_EXTERNAL, L_ALL,
			     "Server %s being introduced by %s", target_p->name, source_p->name);
}

/* ms_sid()
 *  parv[0] = sender prefix
 *  parv[1] = servername
 *  parv[2] = serverinfo/hopcount
 *  parv[3] = sid of new server
 *  parv[4] = serverinfo
 */
static void
ms_sid(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	char info[REALLEN + 1];
	struct Client *target_p;
	struct ConfItem *conf;
	struct MatchItem *match_item;
	int hlined = 0;
	int llined = 0;
	dlink_node *ptr;
	char *name;
	char *sid;
	int hop;
#define SID_NAME	parv[1]
#define SID_HOP		parv[2]
#define SID_SID		parv[3]
#define SID_GECOS	parv[4]

	name = SID_NAME;
	hop = atoi(SID_HOP);
	sid = SID_SID;

	/* Just to be sure -A1kmm. */
	if(!IsServer(source_p))
		return;

	strlcpy(info, SID_GECOS, sizeof(info));

	/* collision on SID? */
	if((target_p = hash_find_id(SID_SID)) != NULL)
	{
		sendto_one(client_p, "ERROR :SID %s already exists", SID_SID);
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s cancelled, SID %s already exists",
				     get_client_name(client_p, SHOW_IP), SID_SID);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s cancelled, SID %s already exists",
				     client_p->name, SID_SID);
		exit_client(client_p, client_p, &me, "Server Exists");
		return;
	}

	/* collision on name? */
	if((target_p = server_exists(SID_NAME)) != NULL)
	{
		sendto_one(client_p, "ERROR :Server %s already exists", SID_NAME);
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s cancelled, server %s already exists",
				     get_client_name(client_p, SHOW_IP), SID_NAME);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s cancelled, server %s already exists",
				     client_p->name, SID_NAME);
		exit_client(client_p, client_p, &me, "Server Exists");
		return;
	}

	/* User nicks never have '.' in them and server names
	 * must always have '.' in them.
	 */
	if(strchr(SID_NAME, '.') == NULL ||	/* servernames must have a '.' and nicks must not */
	   strlen(SID_NAME) > HOSTLEN)	/* ensure the name of the server is not too long  */
	{
		/* Server trying to use the same name as a person. Would
		 * cause a fair bit of confusion. Enough to make it hellish
		 * for a while and servers to send stuff to the wrong place.
		 */
		sendto_one(client_p, "ERROR :Invalid servername");
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s cancelled: servername name %s invalid",
				     get_client_name(client_p, SHOW_IP), SID_NAME);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s cancelled: Server/nick collision on %s",
				     get_client_name(client_p, MASK_IP), SID_NAME);
		exit_client(client_p, client_p, client_p, "Nick as Server");
		return;
	}

	/* Server is informing about a new server behind
	 * this link. Create REMOTE server structure,
	 * add it to list and propagate word to my other
	 * server links...
	 */
	if(parc == 1 || info[0] == '\0')
	{
		sendto_one(client_p, "ERROR :No server info specified for %s", name);
		return;
	}

	/* See if the newly found server is behind a guaranteed
	 * leaf. If so, close the link.
	 */
	DLINK_FOREACH(ptr, leaf_items.head)
	{
		conf = ptr->data;

		if(match(conf->name, client_p->name))
		{
			match_item = (struct MatchItem *) map_to_conf(conf);
			if(match(match_item->host, name))
				llined++;
		}
	}

	DLINK_FOREACH(ptr, hub_items.head)
	{
		conf = ptr->data;

		if(match(conf->name, client_p->name))
		{
			match_item = (struct MatchItem *) map_to_conf(conf);

			if(match(match_item->host, name))
				hlined++;
		}
	}

	/* Ok, this way this works is
	 *
	 * A server can have a CONF_HUB allowing it to introduce servers
	 * behind it.
	 *
	 * connect {
	 *            name = "irc.bighub.net";
	 *            hub_mask="*";
	 *            ...
	 * 
	 * That would allow "irc.bighub.net" to introduce anything it wanted..
	 *
	 * However
	 *
	 * connect {
	 *            name = "irc.somehub.fi";
	 *            hub_mask="*";
	 *            leaf_mask="*.edu";
	 *...
	 * Would allow this server in finland to hub anything but
	 * .edu's
	 */

	/* Ok, check client_p can hub the new server, and make sure it's not a LL */
	if(!hlined)
	{
		/* OOOPs nope can't HUB */
		sendto_realops_flags(UMODE_ALL, L_ADMIN, "Non-Hub link %s introduced %s.",
				     get_client_name(client_p, SHOW_IP), SID_NAME);
		sendto_realops_flags(UMODE_ALL, L_OPER, "Non-Hub link %s introduced %s.",
				     get_client_name(client_p, MASK_IP), SID_NAME);
		exit_client(NULL, source_p, &me, "No matching hub_mask.");
		return;
	}

	/* Check for the new server being leafed behind this HUB */
	if(llined)
	{
		/* OOOPs nope can't HUB this leaf */
		sendto_realops_flags(UMODE_ALL, L_ADMIN,
				     "Link %s introduced leafed server %s.",
				     get_client_name(client_p, SHOW_IP), SID_NAME);
		sendto_realops_flags(UMODE_ALL, L_OPER,
				     "Link %s introduced leafed server %s.",
				     client_p->name, SID_NAME);
		exit_client(NULL, client_p, &me, "Leafed Server.");
		return;
	}

	target_p = make_client(client_p);
	make_server(target_p);
	target_p->hopcount = hop;

	strlcpy(target_p->name, SID_NAME, sizeof(target_p->name));
	strlcpy(target_p->id, SID_SID, sizeof(target_p->id));

	set_server_gecos(target_p, info);

	strlcpy(target_p->serv->up, source_p->name, sizeof(target_p->serv->up));
	target_p->servptr = source_p;

	SetServer(target_p);

	dlinkAdd(target_p, &target_p->node, &global_client_list);
	dlinkAddTail(target_p, make_dlink_node(), &global_serv_list);

	hash_add_client(target_p);
	dlinkAdd(target_p, &target_p->lnode, &target_p->servptr->serv->servers);

	hash_add_id(target_p);

	/*
	 * sendto_server() does the work of a nasty DLINK_FOREACH call
	 * that used to be here
	 */
	sendto_server(client_p, PROTO_NEW, PROTO_CUR,
		      ":%s SID %s %d %s :%s%s",
		      ID_or_name(source_p, client_p), target_p->name, hop + 1,
		      SID_SID, IsHidden(target_p) ? "(H) " : "", target_p->info);
	sendto_server(client_p, PROTO_NUL, PROTO_MIN,
		      ":%s SERVER %s %d :%s%s",
		      source_p->name, target_p->name, hop + 1,
		      IsHidden(target_p) ? "(H) " : "", target_p->info);

	sendto_realops_flags(UMODE_EXTERNAL, L_ALL,
			     "Server %s being introduced by %s", target_p->name, source_p->name);
}

/* set_server_gecos()
 *
 * input	- pointer to client
 * output	- NONE
 * side effects - servers gecos field is set
 */
static void
set_server_gecos(struct Client *client_p, char *info)
{
	/* check the info for [IP] */
	if(info[0])
	{
		char *p;
		char *s;
		char *t;

		s = info;

		/* we should only check the first word for an ip */
		if((p = strchr(s, ' ')) != NULL)
			*p = '\0';

		/* check for a ] which would symbolise an [IP] */
		if((t = strchr(s, ']')) != NULL)
		{
			/* set s to after the first space */
			if(p)
				s = ++p;
			else
				s = NULL;
		}
		/* no ], put the space back */
		else if(p)
			*p = ' ';

		/* p may have been set to a trailing space, so check s exists and that
		 * it isnt \0 */
		if(s && (*s != '\0'))
		{
			/* a space? if not (H) could be the last part of info.. */
			if((p = strchr(s, ' ')))
				*p = '\0';

			/* check for (H) which is a hidden server */
			if(!strcmp(s, "(H)"))
			{
				SetHidden(client_p);

				/* if there was no space.. theres nothing to set info to */
				if(p)
					s = ++p;
				else
					s = NULL;
			}
			else if(p)
				*p = ' ';

			/* if there was a trailing space, s could point to \0, so check */
			if(s && (*s != '\0'))
				strlcpy(client_p->info, s, sizeof(client_p->info));
			else
				strlcpy(client_p->info, "(Unknown Location)",
					sizeof(client_p->info));
		}
		else
			strlcpy(client_p->info, "(Unknown Location)", sizeof(client_p->info));
	}
	else
		strlcpy(client_p->info, "(Unknown Location)", sizeof(client_p->info));
}

/* bogus_host()
 *
 * inputs	- hostname
 * output	- 1 if a bogus hostname input,
 *              - 0 if its valid
 * side effects	- none
 */
static int
bogus_host(char *host)
{
	unsigned int dots = 0;
	char *s;

	for(s = host; *s; s++)
	{
		if(!IsServChar(*s))
			return (1);

		if('.' == *s)
			++dots;
	}

	return (!dots);
}

/* server_exists()
 *
 * inputs	- servername
 * output	- 1 if server exists, 0 if doesnt exist
 */
static struct Client *
server_exists(char *servername)
{
	struct Client *target_p;
	dlink_node *ptr;

	DLINK_FOREACH(ptr, global_serv_list.head)
	{
		target_p = ptr->data;

		if(match(target_p->name, servername) || match(servername, target_p->name))
			return (target_p);
	}

	return (NULL);
}
