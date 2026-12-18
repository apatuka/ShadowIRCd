/*
 * Proof of concept series: ConferenceRoom cloaking.
 * Copyright (c) 2005 William Pitcock
 *
 * The only condition for use of this code is that I am properly
 * accredited.
 *
 * Revision history:
 * - New handling for non hosted IP's.
 */

#include "stdinc.h"
#include "tools.h"
#include "s_user.h"
#include "s_conf.h"
#include "client.h"
#include "common.h"
#include "sprintf_irc.h"
#include "hook.h"

char *cloak_host(char *input)
{
	static char out[63];
	static char crypthost[63];
	char *ptr;
	int cycles = 0;
	int rint = 0;
	int dots = 0;
	int isip = 0;

	ptr = out;

	strcpy(crypthost, (char *) crypt(input, input));
	strcpy(crypthost, (char *) crypt(crypthost, input));

	srand(time(NULL));

	if (!isalpha(input[cycles]) && strlen(input) < 16)
		isip = 1;

	if (isip == 0)
	{
		*ptr++ = '=';

		while(input[cycles])
		{
			rint = rand() % 10;
			if (isalpha(input[cycles]) && cycles < 10 && dots == 0)
				*ptr++ = crypthost[cycles + 2];
			else if (isalpha(input[cycles]) || input[cycles] == '-' || input[cycles] == '.')
			{
				*ptr++ = input[cycles];
				dots++;
			}
			else
				*ptr++ = 48 + rint;
	
			cycles++;
		}
	}
	else
	{
		while(input[cycles])
		{
			if (dots < 3)
				*ptr++ = input[cycles];
			else
				*ptr++ = 48 + (rand() % 10);
			if (input[cycles] == '.')
				dots++;

			cycles++;
		}
		*ptr++ = '=';
	}

	*ptr++ = 0;

	return out;
}

void makevirthost(struct Client *client_p)
{
	strcpy(client_p->virthost, cloak_host(client_p->host));
	client_p->flags |= FLAGS_USERCLOAK;
}

void
_modinit(void)
{
	hook_add_hook("make_virthost", (hookfn *)makevirthost);
}

void
_moddeinit(void)
{
	hook_del_hook("make_virthost", (hookfn *)makevirthost);
}

char *_version = "$Revision: 181 $";
