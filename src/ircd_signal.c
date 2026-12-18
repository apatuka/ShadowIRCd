/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/************************************************************************
 *   IRC - Internet Relay Chat, src/ircd_signal.c
 *   Copyright (C) 1990 Jarkko Oikarinen and
 *                      University of Oulu, Computing Center
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 1, or (at your option)
 *   any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 * $Id: ircd_signal.c 191 2005-04-11 19:35:42Z nenolod $
 */

#include "stdinc.h"
#include "ircd_signal.h"
#include "ircd.h"		/* dorehash */
#include "restart.h"		/* server_reboot */
#include "s_log.h"
#include "memory.h"
#include "s_bsd.h"
#include "send.h"
#include "umodes.h"
#include "balloc.h"
#ifdef _WIN32
void
setup_signals(void)
{
	/* Console processes use the default Windows Ctrl+C handler. */
	signal(SIGINT, SIG_DFL);
}
#else
#undef NDEBUG

/*
 * dummy_handler - don't know if this is really needed but if alarm is still
 * being used we probably will
 */
static void
dummy_handler(int sig)
{
	/* Empty */
}

#ifdef NDEBUG
/*
 * sigsegv_handler -- Handle a possible crash, before the ircd fails.
 *			--nenolod
 */
static void
sigsegv_handler(int sig)
{
#if defined(HAVE_BACKTRACE) && defined(HAVE_BACKTRACE_SYMBOLS)
	void *array[30];
	int size;
	char **lines;
	int i;

	size = backtrace (array, 30);
	lines = backtrace_symbols (array, size);

	sendto_realops_flags (UMODE_SERVNOTICE, L_ALL,
		"There was a major problem detected. (%d stack lines)", size);

	for (i = 0; i < size; i++)
		sendto_realops_flags (UMODE_SERVNOTICE, L_ALL, "%s", lines[i]);

	MyFree (lines);
#endif

	server_reboot();
}
#endif

/*
 * sigterm_handler - exit the server
 */
static void
sigterm_handler(int sig)
{
	/* XXX we had a flush_connections() here - we should close all the
	 * connections and flush data. read server_reboot() for my explanation.
	 *     -- adrian
	 */
	ilog(L_CRIT, "Server killed By SIGTERM");
	exit(-1);
}

/* 
 * sighup_handler - reread the server configuration
 */
static void
sighup_handler(int sig)
{
	dorehash = 1;
}

/*
 * sigusr1_handler - reread the motd file
 */
static void
sigusr1_handler(int sig)
{
	doremotd = 1;
}

/*
 * 
 * inputs	- nothing
 * output	- nothing
 * side effects - Reaps zombies periodically
 * -AndroSyn
 */
static void
sigchld_handler(int sig)
{
	int status;
	waitpid(-1, &status, WNOHANG);
}

/*
 * sigint_handler - restart the server
 */
static void
sigint_handler(int sig)
{
	static int restarting = 0;

	if(server_state.foreground)
	{
		ilog(L_WARN, "Server exiting on SIGINT");
		exit(0);
	}
	else
	{
		ilog(L_WARN, "Server Restarting on SIGINT");
		if(restarting == 0)
		{
			restarting = 1;
			server_reboot();
		}
	}
}

/*
 * setup_signals - initialize signal handlers for server
 */
void
setup_signals()
{
	struct sigaction act;

	act.sa_flags = 0;
	act.sa_handler = SIG_IGN;
	sigemptyset(&act.sa_mask);
	sigaddset(&act.sa_mask, SIGPIPE);
	sigaddset(&act.sa_mask, SIGALRM);
#ifdef SIGTRAP
	sigaddset(&act.sa_mask, SIGTRAP);
#endif

#ifdef SIGWINCH
	sigaddset(&act.sa_mask, SIGWINCH);
	sigaction(SIGWINCH, &act, 0);
#endif
	sigaction(SIGPIPE, &act, 0);
#ifdef SIGTRAP
	sigaction(SIGTRAP, &act, 0);
#endif

	act.sa_handler = dummy_handler;
	sigaction(SIGALRM, &act, 0);

	act.sa_handler = sighup_handler;
	sigemptyset(&act.sa_mask);
	sigaddset(&act.sa_mask, SIGHUP);
	sigaction(SIGHUP, &act, 0);

	act.sa_handler = sigint_handler;
	sigaddset(&act.sa_mask, SIGINT);
	sigaction(SIGINT, &act, 0);

	act.sa_handler = sigterm_handler;
	sigaddset(&act.sa_mask, SIGTERM);
	sigaction(SIGTERM, &act, 0);

	act.sa_handler = sigusr1_handler;
	sigaddset(&act.sa_mask, SIGUSR1);
	sigaction(SIGUSR1, &act, 0);

	act.sa_handler = sigchld_handler;
	sigaddset(&act.sa_mask, SIGCHLD);
	sigaction(SIGCHLD, &act, 0);

#ifdef NDEBUG
	act.sa_handler = sigsegv_handler;
	sigaddset(&act.sa_mask, SIGSEGV);
	sigaction(SIGSEGV, &act, 0);
#endif
}

#endif
