/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/*
 *  m_mkpasswd.c: Generate an Argon2id hash for an operator.
 *
 *  Copyright 2002 W. Campbell and the ircd-hybrid development team
 *  Based on mkpasswd.c, originally by Nelson Minar (minar@reed.edu)
 *
 *  You can use this code in any way as long as these names remain.
 *
 *  $Id: mkpasswd.c 191 2005-04-11 19:35:42Z nenolod $
 */

/* List of ircd includes from ../include/ */
#include "stdinc.h"
#include "oper_hash.h"
#include "handlers.h"
#include "client.h"
#include "common.h"		/* FALSE bleah */
#include "ircd.h"
#include "irc_string.h"
#include "numeric.h"
#include "fdlist.h"
#include "s_bsd.h"
#include "s_conf.h"
#include "s_log.h"
#include "s_serv.h"
#include "send.h"
#include "msg.h"
#include "parse.h"
#include "modules.h"

static void mo_mkpasswd(struct Client *client_p, struct Client *source_p, int parc, char *parv[]);

struct Message mkpasswd_msgtab = {
	"MKPASSWD", 0, 0, 1, 2, MFLG_SLOW, 0,
	{m_unregistered, m_not_oper, m_ignore, mo_mkpasswd, m_ignore}
};

#ifndef STATIC_MODULES
void
_modinit(void)
{
	mod_add_cmd(&mkpasswd_msgtab);
}

void
_moddeinit(void)
{
	mod_del_cmd(&mkpasswd_msgtab);
}

const char *_version = "$Revision: 191 $";
#endif

static void
mo_mkpasswd(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	char hash[OPER_HASH_SIZE];
	if (parc < 2 || !*parv[1])
		sendto_one(source_p, form_str(ERR_NEEDMOREPARAMS), me.name, parv[0], "MKPASSWD");
	else if (oper_hash(hash, parv[1]))
		sendto_one(source_p, ":%s NOTICE %s :%s", me.name, parv[0], hash);
	else
		sendto_one(source_p, ":%s NOTICE %s :Password hashing failed", me.name, parv[0]);
}
