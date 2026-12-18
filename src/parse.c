/*
 *  shadowircd: an advanced Internet Relay Chat Daemon(ircd).
 *  parse.c: The message parser.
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
 *  $Id: parse.c 191 2005-04-11 19:35:42Z nenolod $
 */

#include "stdinc.h"
#include "anope.h"
#include "parse.h"
#include "client.h"
#include "channel.h"
#include "handlers.h"
#include "common.h"
#include "hash.h"
#include "irc_string.h"
#include "sprintf_irc.h"
#include "ircd.h"
#include "numeric.h"
#include "s_log.h"
#include "s_stats.h"
#include "send.h"
#include "ircd_handler.h"
#include "msg.h"
#include "s_conf.h"
#include "memory.h"
#include "s_serv.h"

extern dlink_list alconf_items;

/*
 * NOTE: parse() should not be called recursively by other functions!
 */
static char *sender;
static char *para[MAXPARA + 1];
static char buffer[1024];

static void remove_unknown(struct Client *, char *, char *);
static void do_numeric(char[], struct Client *, struct Client *, int, char **);
static void handle_command(struct Message *, struct Client *,
			   struct Client *, unsigned int, char **);

struct MessageHash *msg_hash_table[MAX_MSG_HASH];

/* This hash function sucks. */
static int
cmd_hash(const char *p)
{
	int hash_val = 0;

	while(*p)
	{
		hash_val += ((int) (*p) & 0xDF);
		p++;
	}

	return (hash_val % MAX_MSG_HASH);
}

/* turn a string into a parc/parv pair */
static inline int
string_to_array(char *string, char *parv[MAXPARA])
{
	char *p;
	char *buf = string;
	int x = 1;

	parv[x] = NULL;

	while(*buf == ' ')	/* skip leading spaces */
		buf++;

	if(*buf == '\0')	/* ignore all-space args */
		return (x);

	do
	{
		if(*buf == ':')	/* Last parameter */
		{
			buf++;
			parv[x++] = buf;
			parv[x] = NULL;
			return (x);
		}
		else
		{
			parv[x++] = buf;
			parv[x] = NULL;

			if((p = strchr(buf, ' ')) != NULL)
			{
				*p++ = '\0';
				buf = p;
			}
			else
				return (x);
		}

		while(*buf == ' ')
			buf++;

		if(*buf == '\0')
			return (x);
	}
	while(x < MAXPARA - 1);

	if(*p == ':')
		p++;

	parv[x++] = p;
	parv[x] = NULL;
	return (x);
}

/*
 * parse a buffer.
 *
 * NOTE: parse() should not be called recursively by any other functions!
 */
void
parse(struct Client *client_p, char *pbuffer, char *bufend)
{
	struct Client *from = client_p;
	char *ch;
	char *s;
	char *numeric = 0;
	unsigned int i = 0;
	int paramcount;
	int mpara = 0;
	struct Message *mptr = NULL;

	if(IsDefunct(client_p))
		return;

	assert(client_p->localClient->fd >= 0);
	assert((bufend - pbuffer) < 512);

	for(ch = pbuffer; *ch == ' '; ch++)	/* skip spaces */
		/* null statement */ ;

	para[0] = from->name;

	if(*ch == ':')
	{
		ch++;

		/* Copy the prefix to 'sender' assuming it terminates
		 * with SPACE (or NULL, which is an error, though).
		 */
		sender = ch;

		if((s = strchr(ch, ' ')) != NULL)
		{
			*s = '\0';
			s++;
			ch = s;
		}

		if(*sender && IsServer(client_p))
		{
			/*
			 * XXX it could be useful to know which of these occurs most frequently.
			 * the ID check should always come first, though, since it is so easy.
			 */
			if((from = find_person(sender)) == NULL)
				from = find_server(sender);

			/* Hmm! If the client corresponding to the
			 * prefix is not found--what is the correct
			 * action??? Now, I will ignore the message
			 * (old IRC just let it through as if the
			 * prefix just wasn't there...) --msa
			 */
			if(from == NULL)
			{
				ServerStats->is_unpf++;
				remove_unknown(client_p, sender, pbuffer);
				return;
			}

			para[0] = from->name;

			if(from->from != client_p)
			{
				ServerStats->is_wrdi++;
				return;
			}
		}

		while(*ch == ' ')
			ch++;
	}

	if(*ch == '\0')
	{
		ServerStats->is_empt++;
		return;
	}

	/* Extract the command code from the packet.  Point s to the end
	 * of the command code and calculate the length using pointer
	 * arithmetic.  Note: only need length for numerics and *all*
	 * numerics must have parameters and thus a space after the command
	 * code. -avalon
	 */

	/* EOB is 3 chars long but is not a numeric */
	if(*(ch + 3) == ' ' &&	/* ok, lets see if its a possible numeric.. */
	   IsDigit(*ch) && IsDigit(*(ch + 1)) && IsDigit(*(ch + 2)))
	{
		mptr = NULL;
		numeric = ch;
		paramcount = MAXPARA;
		ServerStats->is_num++;
		s = ch + 3;	/* I know this is ' ' from above if            */
		*s++ = '\0';	/* blow away the ' ', and point s to next part */
	}
	else
	{
		int ii = 0;
		struct ConfItem *alias_conf;
		struct Alias *alconf;
		dlink_node *ptr = NULL;
		char command_buf[IRCD_BUFSIZE];
		if((s = strchr(ch, ' ')) != NULL)
			*s++ = '\0';

		if (MyClient(client_p) && anope_alias(client_p, ch, s))
			return;

		/* We should only look for aliases for local clients only! --nenolod */
		if(MyClient(client_p))
		{
			/* Look for known aliases before the actual commands.
			 * This probably isn't very efficient...any ideas? --anifinder
			 */
			DLINK_FOREACH(ptr, alconf_items.head)
			{
				alias_conf = ptr->data;
				alconf = (struct Alias *) map_to_conf(alias_conf);
				if(EmptyString(alias_conf->name))
					continue;

				if(irccmp(alias_conf->name, ch) == 0)
				{
					alconf = (struct Alias *) map_to_conf(alias_conf);

					if(alconf->command && irccmp(alconf->command, ch))	/* Prevent infinite loops */
					{
						/* build the string */
						strcpy(command_buf, alconf->command);
						if(s)
							strcat(command_buf, s);
						/* do the alias. */
						parse(from, command_buf, command_buf + strlen(command_buf));	/* Isn't recursion fun? */
					}
					else
						return;	/* Somehow, the alias directive is screwed. Give up parsing. */
					if(alconf->override)
						return;	/* Stop parsing if command override is enabled */
				}
			}
		}
		mptr = find_command(ch);

		if((mptr == NULL) || (mptr->cmd == NULL))
		{
			/* Note: Give error message *only* to recognized
			 * persons. It's a nightmare situation to have
			 * two programs sending "Unknown command"'s or
			 * equivalent to each other at full blast....
			 * If it has got to person state, it at least
			 * seems to be well behaving. Perhaps this message
			 * should never be generated, though...  --msa
			 * Hm, when is the buffer empty -- if a command
			 * code has been found ?? -Armin
			 */
			if(pbuffer[0] != '\0')
			{
				if(IsPerson(from))
					sendto_one(from, form_str(ERR_UNKNOWNCOMMAND),
						   me.name, from->name, ch);
			}

			ServerStats->is_unco++;
			return;
		}

		paramcount = mptr->parameters;
		mpara = mptr->maxpara;

		ii = bufend - ((s) ? s : ch);
		mptr->bytes += ii;
	}

	if(s != NULL)
		i = string_to_array(s, para);
	else
	{
		i = 0;
		para[1] = NULL;
	}

	if(mptr == NULL)
		do_numeric(numeric, client_p, from, i, para);
	else
		handle_command(mptr, client_p, from, i, para);
}

/* handle_command()
 *
 * inputs	- pointer to message block
 *		- pointer to client
 *		- pointer to client message is from
 *		- count of number of args
 *		- pointer to argv[] array
 * output	- -1 if error from server
 * side effects	-
 */
static void
handle_command(struct Message *mptr, struct Client *client_p,
	       struct Client *from, unsigned int i, char *hpara[MAXPARA])
{
	MessageHandler handler = 0;

	if(IsServer(client_p))
		mptr->rcount++;

	mptr->count++;

	/* New patch to avoid server flooding from unregistered connects
	 * - Pie-Man 07/27/2000
	 */
	if(!IsRegistered(client_p))
	{
		/* if its from a possible server connection
		 * ignore it.. more than likely its a header thats sneaked through
		 */
		if((IsHandshake(client_p) || IsConnecting(client_p) ||
		    IsServer(client_p)) && !(mptr->flags & MFLG_UNREG))
			return;
	}

	handler = mptr->handlers[client_p->handler];

	/* check right amount of params is passed... --is */
	if(i < mptr->parameters)
	{
		if(!IsServer(client_p))
		{
			sendto_one(client_p, form_str(ERR_NEEDMOREPARAMS),
				   me.name, EmptyString(hpara[0]) ? "*" : hpara[0], mptr->cmd);
		}
		else
		{
			sendto_realops_flags(UMODE_ALL, L_ALL,
					     "Dropping server %s due to (invalid) command '%s' "
					     "with only %d arguments (expecting %d).",
					     client_p->name, mptr->cmd, i, mptr->parameters);
			ilog(L_CRIT,
			     "Insufficient parameters (%d) for command '%s' from %s.", i,
			     mptr->cmd, client_p->name);
			exit_client(client_p, client_p, client_p,
				    "Not enough arguments to server command.");
		}
	}
	else
		(*handler) (client_p, from, i, hpara);
}

void
mod_add_cmd(struct Message *msg)
{
	struct MessageHash *ptr;
	struct MessageHash *last_ptr = NULL;
	struct MessageHash *new_ptr;

	int msgindex;

	if(msg == NULL)
		return;

	msgindex = cmd_hash(msg->cmd);

	for(ptr = msg_hash_table[msgindex]; ptr; ptr = ptr->next)
	{
		if(strcasecmp(msg->cmd, ptr->cmd) == 0)
			return;	/* Its already added */
		last_ptr = ptr;
	}

	new_ptr = (struct MessageHash *) MyMalloc(sizeof(struct MessageHash));

	new_ptr->next = NULL;
	DupString(new_ptr->cmd, msg->cmd);
	new_ptr->msg = msg;

	msg->count = 0;
	msg->rcount = 0;
	msg->bytes = 0;

	if(last_ptr == NULL)
		msg_hash_table[msgindex] = new_ptr;
	else
		last_ptr->next = new_ptr;
}

void
mod_del_cmd(struct Message *msg)
{
	struct MessageHash *ptr;
	struct MessageHash *last_ptr = NULL;
	int msgindex;

	if(msg == NULL)
		return;

	msgindex = cmd_hash(msg->cmd);

	for(ptr = msg_hash_table[msgindex]; ptr; ptr = ptr->next)
	{
		if(strcasecmp(msg->cmd, ptr->cmd) == 0)
		{
			MyFree(ptr->cmd);
			if(last_ptr != NULL)
				last_ptr->next = ptr->next;
			else
				msg_hash_table[msgindex] = ptr->next;
			MyFree(ptr);
			return;
		}
		last_ptr = ptr;
	}
}

struct Message *
find_command(const char *cmd)
{
	struct MessageHash *ptr;
	int msgindex;

	msgindex = cmd_hash(cmd);

	for(ptr = msg_hash_table[msgindex]; ptr; ptr = ptr->next)
	{
		if(strcasecmp(cmd, ptr->cmd) == 0)
			return (ptr->msg);
	}

	return NULL;
}

/* report_messages()
 *
 * inputs	- pointer to client to report to
 * output	- NONE
 * side effects	- client is shown list of commands
 */
void
report_messages(struct Client *source_p)
{
	struct MessageHash *ptr;
	int i;

	for (i = 0; i < MAX_MSG_HASH; i++)
		for (ptr = msg_hash_table[i]; ptr; ptr = ptr->next)
			sendto_one(source_p, form_str(RPL_STATSCOMMANDS),
					me.name, source_p->name, ptr->cmd,
					ptr->msg->count, ptr->msg->bytes,
					ptr->msg->rcount);
}

/* list_commands()
 *
 * inputs	- pointer to client to report to
 * output	- NONE
 * side effects	- client is shown list of commands and aliases
 */
void
list_commands(struct Client *source_p)
{
	struct MessageHash *ptr;
	dlink_node *alptr;
	struct ConfItem *alconf;
	struct Alias *alias;
	int i;

	sendto_one(source_p, ":%s NOTICE %s :Commands:", me.name, source_p->name);

	for(i = 0; i < MAX_MSG_HASH; i++)
		for(ptr = msg_hash_table[i]; ptr; ptr = ptr->next)
			sendto_one(source_p, ":%s NOTICE %s :%s",
				   me.name, source_p->name, ptr->cmd);

	sendto_one(source_p, ":%s NOTICE %s :Aliases:", me.name, source_p->name);

	DLINK_FOREACH(alptr, alconf_items.head)
	{
		alconf = alptr->data;
		alias = (struct Alias *) map_to_conf(alconf);

		sendto_one(source_p, ":%s NOTICE %s :%s -> %s", me.name, source_p->name,
			   alconf->name, alias->command);
	}
}

/* remove_unknown()
 *
 * inputs	- 
 * output	- 
 * side effects	- 
 */
static void
remove_unknown(struct Client *client_p, char *lsender, char *lbuffer)
{
	if(!IsRegistered(client_p))
		return;

	if(IsClient(client_p))
	{
		sendto_realops_flags(UMODE_DEBUG, L_ALL,
				     "Weirdness: Unknown client prefix (%s) from %s, Ignoring %s",
				     lbuffer, get_client_name(client_p, HIDE_IP), lsender);
		return;
	}

	/* Not from a server so don't need to worry about it.
	 */
	if(!IsServer(client_p))
		return;

	/* Do kill if it came from a server because it means there is a ghost
	 * user on the other server which needs to be removed. -avalon
	 * Tell opers about this. -Taner
	 */
	/* '.something'      is an ID      (KILL)
	 * 'nodots'          is a nickname (KILL)
	 * 'no.dot.at.start' is a server   (SQUIT)
	 */
	if((lsender[0] == '.') || !strchr(lsender, '.'))
		sendto_one(client_p, ":%s KILL %s :%s (Unknown Client)", me.name, lsender, me.name);
	else
	{
		sendto_realops_flags(UMODE_DEBUG, L_ADMIN,
				     "Unknown prefix (%s) from %s, Squitting %s",
				     lbuffer, get_client_name(client_p, SHOW_IP), lsender);
		sendto_realops_flags(UMODE_DEBUG, L_OPER,
				     "Unknown prefix (%s) from %s, Squitting %s",
				     lbuffer, client_p->name, lsender);
		sendto_one(client_p, ":%s SQUIT %s :(Unknown prefix (%s) from %s)",
			   me.name, lsender, lbuffer, client_p->name);
	}
}

/*
 *
 *      parc    number of arguments ('sender' counted as one!)
 *      parv[0] pointer to 'sender' (may point to empty string) (not used)
 *      parv[1]..parv[parc-1]
 *              pointers to additional parameters, this is a NULL
 *              terminated list (parv[parc] == NULL).
 *
 * *WARNING*
 *      Numerics are mostly error reports. If there is something
 *      wrong with the message, just *DROP* it! Don't even think of
 *      sending back a neat error message -- big danger of creating
 *      a ping pong error message...
 */
static void
do_numeric(char numeric[], struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	struct Client *target_p;
	struct Channel *chptr;

	if(parc < 2 || !IsServer(source_p))
		return;

	/* Remap low number numerics. */
	if(numeric[0] == '0')
		numeric[0] = '1';

	/* Prepare the parameter portion of the message into 'buffer'.
	 * (Because the buffer is twice as large as the message buffer
	 * for the socket, no overflow can occur here... ...on current
	 * assumptions--bets are off, if these are changed --msa)
	 * Note: if buffer is non-empty, it will begin with SPACE.
	 */
	if(parc > 1)
	{
		char *t = buffer;	/* Current position within the buffer */
		int i;
		int tl;		/* current length of presently being built string in t */

		for(i = 2; i < (parc - 1); i++)
		{
			tl = ircsprintf(t, " %s", parv[i]);
			t += tl;
		}

		ircsprintf(t, " :%s", parv[parc - 1]);
	}

	if(((target_p = find_person(parv[1])) != NULL) ||
	   ((target_p = find_server(parv[1])) != NULL))
	{
		if(IsMe(target_p))
		{
			/*
			 * We shouldn't get numerics sent to us,
			 * any numerics we do get indicate a bug somewhere..
			 */
			/* ugh.  this is here because of nick collisions.  when two servers
			 * relink, they burst each other their nicks, then perform collides.
			 * if there is a nick collision, BOTH servers will kill their own
			 * nicks, and BOTH will kill the other servers nick, which wont exist,
			 * because it will have been already killed by the local server.
			 *
			 * unfortunately, as we cant guarantee other servers will do the
			 * "right thing" on a nick collision, we have to keep both kills.  
			 * ergo we need to ignore ERR_NOSUCHNICK. --fl_
			 */
			/* quick comment. This _was_ tried. i.e. assume the other servers
			 * will do the "right thing" and kill a nick that is colliding.
			 * unfortunately, it did not work. --Dianora
			 */
			if(atoi(numeric) != ERR_NOSUCHNICK)
				sendto_realops_flags(UMODE_ALL, L_ADMIN,
						     "*** %s(via %s) sent a %s numeric to me: %s",
						     source_p->name, client_p->name, numeric,
						     buffer);
			return;
		}
		else if(target_p->from == client_p)
		{
			/* This message changed direction (nick collision?)
			 * ignore it.
			 */
			return;
		}

		/* csircd will send out unknown umode flag for +a (admin), drop it here. */
		if((atoi(numeric) == ERR_UMODEUNKNOWNFLAG) && MyClient(target_p))
			return;

		if(!MyClient(target_p) && (target_p->from->protocol > PROTO_MIN) && HasID(source_p))
			sendto_one(target_p, ":%s %s %s%s", source_p->id, numeric,
				   target_p->id, buffer);
		else		/* either it is our client, or a client linked throuh a non-ts6 server. must use names! */
			sendto_one(target_p, ":%s %s %s%s", source_p->name, numeric,
				   target_p->name, buffer);
		return;
	}
	else if((chptr = hash_find_channel(parv[1])) != NULL)
		sendto_channel_local(ALL_MEMBERS, chptr,
				     ":%s %s %s %s",
				     source_p->name, numeric, chptr->chname, buffer);
}

/* m_not_oper()
 * inputs	- 
 * output	-
 * side effects	- just returns a nastyogram to given user
 */
void
m_not_oper(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	sendto_one(source_p, form_str(ERR_NOPRIVILEGES), me.name, parv[0]);
}

void
m_unregistered(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	/* bit of a hack.
	 * I don't =really= want to waste a bit in a flag
	 * number_of_nick_changes is only really valid after the client
	 * is fully registered..
	 */
	if(client_p->localClient->number_of_nick_changes == 0)
	{
		sendto_one(client_p, ":%s %d * %s :Register first.",
			   me.name, ERR_NOTREGISTERED, parv[0]);
		client_p->localClient->number_of_nick_changes++;
	}
}

void
m_registered(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	sendto_one(client_p, form_str(ERR_ALREADYREGISTRED), me.name, parv[0]);
}

void
m_ignore(struct Client *client_p, struct Client *source_p, int parc, char *parv[])
{
	return;
}
