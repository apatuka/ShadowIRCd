/*
 * shadowircd: an advanced IRC daemon (ircd)
 * Copyright (c) 2005 William Pitcock, ShadowIRCd development group.
 *
 * ShadowIRCd is free software, licensed under the Shadow Public License.
 * For details on licensing, see LICENSE in the root of this source tree.
 *
 * $Id: help.h 191 2005-04-11 19:35:42Z nenolod $
 */
#ifndef HELP_H
#define HELP_H
#include "ircd_defs.h"

struct helpEntry {
	char		*name;
	dlink_list	lines;
};

struct helpLine {
	char	line[BUFSIZE];
	short	operonly;
};

dlink_list help_entries;
#endif
