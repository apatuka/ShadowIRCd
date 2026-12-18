/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/*
 *  shadowircd: an advanced Internet Relay Chat Daemon(ircd).
 *  ircd.c: Starts up and runs the ircd.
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
 *  $Id: ircd.c 229 2005-04-19 06:22:51Z nenolod $
 */

#include "stdinc.h"
#ifdef _WIN32
#include <psapi.h>
#else
#include "rlimits.h"
#endif
#include "s_user.h"
#include "tools.h"
#include "ircd.h"
#include "channel.h"
#include "channel_mode.h"
#include "client.h"
#include "common.h"
#include "event.h"
#include "fdlist.h"
#include "hash.h"
#include "irc_string.h"
#include "sprintf_irc.h"
#include "ircdauth.h"
#include "ircd_signal.h"
#include "list.h"
#include "motd.h"
#include "ircd_handler.h"
#include "msg.h"		/* msgtab */
#include "hostmask.h"
#include "numeric.h"
#include "parse.h"
#include "irc_res.h"
#include "restart.h"
#include "s_auth.h"
#include "s_bsd.h"
#include "s_conf.h"
#include "s_log.h"
#include "s_misc.h"
#include "s_serv.h"		/* try_connections */
#include "s_stats.h"
#include "send.h"
#include "whowas.h"
#include "modules.h"
#include "memory.h"
#include "hook.h"
#include "ircd_getopt.h"
#include "balloc.h"
#include "dh.h"
#include "reject.h"
#include "newconf.h"
#include "simban.h"
#include "isupport.h"

/* Try and find the correct name to use with getrlimit() for setting the max.
 * number of files allowed to be open by this process.
 */

/* /quote set variables */
struct SetOptions GlobalSetOptions;

/* configuration set from ircd.conf */
struct config_file_entry ConfigFileEntry;
/* server info set from ircd.conf */
struct server_info ServerInfo;
/* admin info set from ircd.conf */
struct admin_info AdminInfo = { NULL, NULL, NULL };
struct Counter Count = { 0, 0, 0, 0, 0, 0, 0, 0 };
struct ServerState_t server_state = { 0 };
struct logging_entry ConfigLoggingEntry = { 1, {0}, {0}, {0} };

struct timeval SystemTime;
int ServerRunning;		/* GLOBAL - server execution state */
struct Client me;		/* That's me */
struct LocalUser meLocalUser;	/* That's also part of me */

static unsigned long initialVMTop = 0;	/* top of virtual memory at init */
const char *logFileName = LPATH;
const char *pidFileName = PPATH;

void *this; 				/* craq++ */

char ircd_version[512];
char ircd_revision[512]; /* ircd_version without the base_version */

char **myargv;
int dorehash = 0;
int doremotd = 0;
time_t nextconnect = 1;		/* time for next try_connections call */

/* Set to zero because it should be initialized later using
 * initialize_server_capabs
 */
int default_server_capabs = 0;

int testing_conf = 0;

/* Not sure where to put this. This is for TSSYNC, a new feature. */
time_t ts_offset = 0;

#ifdef HAVE_LIBCRYPTO
int bio_spare_fd = -1;
#endif

int splitmode;
int splitchecking;
int split_users;
unsigned int split_servers;

/* Do klines the same way hybrid-6 did them, i.e. at the
 * top of the next io_loop instead of in the same loop as
 * the klines are being applied.
 *
 * This should fix strange CPU starvation as very indirectly reported.
 * (Why do you people not email bug reports? WHY? WHY?)
 *
 * - Dianora
 */

int rehashed_klines = 0;
int rehashed_xlines = 0;

/*
 * get_vm_top - get the operating systems notion of the resident set size
 */
static unsigned long
get_vm_top(void)
{
#ifdef _WIN32
	PROCESS_MEMORY_COUNTERS counters;
	if(GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
		return (unsigned long)counters.WorkingSetSize;
	return 0;
#else
	/*
	 * NOTE: sbrk is not part of the ANSI C library or the POSIX.1 standard
	 * however it seems that everyone defines it. Calling sbrk with a 0
	 * argument will return a pointer to the top of the process virtual
	 * memory without changing the process size, so this call should be
	 * reasonably safe (sbrk returns the new value for the top of memory).
	 * This code relies on the notion that the address returned will be an 
	 * offset from 0 (NULL), so the result of sbrk is cast to a size_t and 
	 * returned. We really shouldn't be using it here but...
	 */

	void *vptr = sbrk(0);
	return ((unsigned long) vptr);
#endif
}

/*
 * get_maxrss - get the operating systems notion of the resident set size
 */
unsigned long
get_maxrss(void)
{
	unsigned long current = get_vm_top();
	return current > initialVMTop ? current - initialVMTop : 0;
}

/*
 * print_startup - print startup information
 */
static void
print_startup(int pid)
{
	printf("\nRunning in %s mode from %s\n",
	       !server_state.foreground ? "background" : "foreground", ConfigFileEntry.dpath);
}

/* init_sys()
 *
 * inputs	- NONE
 * output	- NONE
 * side effects	- if boot_daemon flag is not set, don't daemonize
 */
static void
init_sys(void)
{
#if defined(RLIMIT_FD_MAX) && defined(HAVE_SYS_RLIMIT_H)
	struct rlimit limit;

	if(!getrlimit(RLIMIT_FD_MAX, &limit))
	{
		if(limit.rlim_max < HARD_FDLIMIT)
		{
			fprintf(stderr, "ircd fd table too big\n");
			fprintf(stderr, "Hard Limit: %ld IRC max: %d\n",
				(long) limit.rlim_max, HARD_FDLIMIT);
			fprintf(stderr, "Fix HARD_FDLIMIT\n");
			exit(-1);
		}

		limit.rlim_cur = limit.rlim_max;	/* make soft limit the max */

		if(setrlimit(RLIMIT_FD_MAX, &limit) == -1)
		{
			fprintf(stderr, "error setting max fd's to %ld\n", (long) limit.rlim_cur);
			exit(EXIT_FAILURE);
		}
	}
#endif
}

#ifndef _WIN32
static void
make_daemon(void)
{
	int pid;

	if((pid = fork()) < 0)
	{
		perror("fork");
		exit(EXIT_FAILURE);
	}
	else if(pid > 0)
	{
		print_startup(pid);
		exit(EXIT_SUCCESS);
	}

	setsid();
}
#endif

static int printVersion = 0;

struct lgetopt myopts[] = {
	{"dlinefile", &ConfigFileEntry.dlinefile,
	 STRING, "File to use for dline.conf"},
	{"configfile", &ConfigFileEntry.configfile,
	 STRING, "File to use for ircd.conf"},
	{"klinefile", &ConfigFileEntry.klinefile,
	 STRING, "File to use for kline.conf"},
	{"xlinefile", &ConfigFileEntry.xlinefile,
	 STRING, "File to use for xline.conf"},
	{"logfile", &logFileName,
	 STRING, "File to use for ircd.log"},
	{"pidfile", &pidFileName,
	 STRING, "File to use for process ID"},
	{"foreground", &server_state.foreground,
	 YESNO, "Run in foreground (don't detach)"},
	{"version", &printVersion,
	 YESNO, "Print version and exit"},
	{"conftest", &testing_conf,
	 YESNO, "Test the configuration files and exit"},
	{"help", NULL, USAGE, "Print this text"},
	{NULL, NULL, STRING, NULL},
};

void
set_time(void)
{
	static char to_send[200];
	struct timeval newtime;
	newtime.tv_sec = 0;
	newtime.tv_usec = 0;

	if(gettimeofday(&newtime, NULL) == -1)
	{
		ilog(L_ERROR, "Clock Failure (%d)", errno);
		sendto_realops_flags(UMODE_ALL, L_ALL,
				     "Clock Failure (%d), TS can be corrupted", errno);
		restart("Clock Failure");
	}

	if(newtime.tv_sec < RealTime)
	{
		ircsprintf(to_send, "System clock is running backwards - (%lu < %lu)",
			   (unsigned long) newtime.tv_sec, (unsigned long) CurrentTime);
		report_error(L_ALL, to_send, me.name, 0);
		set_back_events(CurrentTime - newtime.tv_sec);
	}

	SystemTime.tv_sec = newtime.tv_sec;
	SystemTime.tv_usec = newtime.tv_usec;
}

static void
io_loop(void)
{
	while(ServerRunning)
	{
		/*
		 * Maybe we want a flags word?
		 * ie. if (REHASHED_KLINES(global_flags)) 
		 * SET_REHASHED_KLINES(global_flags)
		 * CLEAR_REHASHED_KLINES(global_flags)
		 *
		 * - Dianora
		 */
		if(rehashed_klines)
		{
			check_conf_klines();
			rehashed_klines = 0;
		}
		else if(rehashed_xlines)
		{
			check_xlines();
			rehashed_xlines = 0;
		}

		/* Run pending events, then get the number of seconds to the next
		 * event
		 */
		while(eventNextTime() <= RealTime)
			eventRun();

		comm_select(500);
		exit_aborted_clients();
		free_exited_clients();

		/* Check to see whether we have to rehash the configuration .. */
		if(dorehash)
		{
			rehash(1);
			dorehash = 0;
		}
		if(doremotd)
		{
			read_message_file(&ConfigFileEntry.motd);
			sendto_realops_flags(UMODE_ALL, L_ALL,
					     "Got signal SIGUSR1, reloading ircd motd file");
			doremotd = 0;
		}
	}
}

/* initalialize_global_set_options()
 *
 * inputs       - none
 * output       - none
 * side effects - This sets all global set options needed 
 */
static void
initialize_global_set_options(void)
{
	memset(&GlobalSetOptions, 0, sizeof(GlobalSetOptions));

	GlobalSetOptions.maxclients = MAXCONN;
	GlobalSetOptions.autoconn = 1;

	GlobalSetOptions.spam_time = MIN_JOIN_LEAVE_TIME;
	GlobalSetOptions.spam_num = MAX_JOIN_LEAVE_COUNT;

	if(ConfigFileEntry.default_floodcount)
		GlobalSetOptions.floodcount = ConfigFileEntry.default_floodcount;
	else
		GlobalSetOptions.floodcount = 10;

	split_servers = ConfigChannel.default_split_server_count;
	split_users = ConfigChannel.default_split_user_count;

	if(split_users && split_servers && (ConfigChannel.no_create_on_split ||
					    ConfigChannel.no_join_on_split))
	{
		splitmode = 1;
		splitchecking = 1;
	}

	GlobalSetOptions.ident_timeout = IDENT_TIMEOUT;
	/* End of global set options */
}

/* initialize_message_files()
 *
 * inputs       - none
 * output       - none
 * side effects - Set up all message files needed, motd etc.
 */
static void
initialize_message_files(void)
{
	init_message_file(USER_MOTD, MPATH, &ConfigFileEntry.motd);
	init_message_file(OPER_MOTD, OPATH, &ConfigFileEntry.opermotd);
	init_message_file(SHRT_MOTD, SMPATH, &ConfigFileEntry.shortmotd);

	read_message_file(&ConfigFileEntry.motd);
	read_message_file(&ConfigFileEntry.opermotd);
	read_message_file(&ConfigFileEntry.shortmotd);
}

/* build_version()
 *
 * inputs       - none
 * output       - none
 * side effects - builds the ircd version string
 */
void
build_version(void)
{
	char *s = PATCHES;
	ircsprintf(ircd_version, "%s-%d.%d%s", BASENAME, MAJOR, MINOR, (*s != 0 ? PATCHES : ""));
	ircsprintf(ircd_revision, "%d.%d%s", MAJOR, MINOR, (*s != 0 ? PATCHES : ""));
}

/* write_pidfile()
 *
 * inputs       - filename+path of pid file
 * output       - NONE
 * side effects - write the pid of the ircd to filename
 */
static void
write_pidfile(const char *filename)
{
	FBFILE *fb;

	if((fb = fbopen(filename, "w")))
	{
		char buff[32];
		unsigned int pid = (unsigned int) getpid();
		size_t nbytes = ircsprintf(buff, "%u\n", pid);

		if((fbputs(buff, fb, nbytes) == -1))
			ilog(L_ERROR, "Error writing %u to pid file %s (%s)",
			     pid, filename, strerror(errno));

		fbclose(fb);
		return;
	}
	else
	{
		ilog(L_ERROR, "Error opening pid file %s", filename);
	}
}

/* check_pidfile()
 *
 * inputs       - filename+path of pid file
 * output       - none
 * side effects - reads pid from pidfile and checks if ircd is in process
 *                list. if it is, gracefully exits
 * -kre
 */
static void
check_pidfile(const char *filename)
{
	FBFILE *fb;
	char buff[32];
	pid_t pidfromfile;

	/* Don't do logging here, since we don't have log() initialised */
	if((fb = fbopen(filename, "r")))
	{
		if(fbgets(buff, 20, fb) == NULL)
		{
			/* log(L_ERROR, "Error reading from pid file %s (%s)", filename,
			 * strerror(errno));
			 */
		}
		else
		{
			pidfromfile = atoi(buff);

#ifdef _WIN32
			HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pidfromfile);
			int running = process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
			if(process)
				CloseHandle(process);
			if(running)
#else
			if(pidfromfile > 0 && !kill(pidfromfile, 0))
#endif
			{
				/* log(L_ERROR, "Server is already running"); */
				printf("ircd: daemon is already running\n");
				exit(-1);
			}
		}

		fbclose(fb);
	}
	else if(errno != ENOENT)
	{
		/* log(L_ERROR, "Error opening pid file %s", filename); */
	}
}

/* setup_corefile()
 *
 * inputs       - nothing
 * output       - nothing
 * side effects - setups corefile to system limits.
 * -kre
 */
static void
setup_corefile(void)
{
#ifdef HAVE_SYS_RESOURCE_H
	struct rlimit rlim;	/* resource limits */

	/* Set corefilesize to maximum */
	if(!getrlimit(RLIMIT_CORE, &rlim))
	{
		rlim.rlim_cur = rlim.rlim_max;
		setrlimit(RLIMIT_CORE, &rlim);
	}
#endif
}

int
main(int argc, char *argv[])
{
#ifdef _WIN32
	server_state.foreground = 1;
#else
	/* Check to see if the user is running
	 * us as root, which is a nono
	 */
	if(geteuid() == 0)
	{
		fprintf(stderr, "Don't run ircd as root!!!\n");
		return (-1);
	}
#endif

	/* save server boot time right away, so getrusage works correctly */
	set_time();

	/* Setup corefile size immediately after boot -kre */
	setup_corefile();

	/* set initialVMTop before we allocate any memory */
	initialVMTop = get_vm_top();

	ServerRunning = 0;

	/* It ain't random, but it ought to be a little harder to guess */
	srand(SystemTime.tv_sec ^ (SystemTime.tv_usec | ((unsigned)getpid() << 20)));
	memset(&me, 0, sizeof(me));
	memset(&meLocalUser, 0, sizeof(meLocalUser));
	me.localClient = &meLocalUser;
	dlinkAdd(&me, &me.node, &global_client_list);	/* Pointer to beginning
							   of Client list */

	memset(&ServerInfo, 0, sizeof(ServerInfo));

	ConfigFileEntry.dpath = DPATH;
	ConfigFileEntry.configfile = CPATH;	/* Server configuration file */
	ConfigFileEntry.klinefile = KPATH;	/* Server kline file         */
	ConfigFileEntry.xlinefile = XPATH;	/* Server xline file         */
	ConfigFileEntry.dlinefile = DLPATH;	/* dline file                */
	ConfigFileEntry.cresvfile = CRESVPATH;	/* channel resv file      */
	ConfigFileEntry.nresvfile = NRESVPATH;	/* nick resv file         */
	myargv = argv;
#ifndef _WIN32
	umask(077);		/* better safe than sorry --SRB */
#endif
	parseargs(&argc, &argv, myopts);

	build_version();

	printf("ShadowIRCd: the ircd of the smart and beautiful people\n");
	printf("Version %s, Copyright (c) 2001 - 2005 ShadowIRCd" 
		" development group.\n", ircd_revision);
	printf("Check out our website at http://www.shadowircd.net.\n");

	if(printVersion)
	{
		exit(EXIT_SUCCESS);
	}

	if(chdir(ConfigFileEntry.dpath))
	{
		perror("chdir");
		exit(EXIT_FAILURE);
	}

	printf("\nPlease report bugs to shadowircd-bugs@lists.berlios.de.\n");
	printf("Report critical bugs to shadowircd-security@lists.berlios.de.\n");

	if(testing_conf)
		server_state.foreground = 1;

#ifndef _WIN32
	if(!server_state.foreground)
		make_daemon();
	else
#endif
		print_startup(getpid());

#ifdef HAVE_LIBCRYPTO
	dh_init();

	SSL_load_error_strings();
	SSLeay_add_ssl_algorithms();
	ServerInfo.ctx = SSL_CTX_new(SSLv23_server_method());
	ServerInfo.ctx2 = SSL_CTX_new(SSLv23_client_method());

	if(!ServerInfo.ctx)
	{
		ERR_print_errors_fp(stderr);
		return 0;
	}

	if(!ServerInfo.ctx2)
	{
		ERR_print_errors_fp(stderr);
		return 0;
	}
#endif

	setup_signals();
	/* We need this to initialise the fd array before anything else */
	fdlist_init();

	if(!server_state.foreground)
		close_all_connections();	/* this needs to be before init_netio()! */
	else
		check_can_use_v6();	/* Done in close_all_connections normally */

	init_log(logFileName);
	init_netio();		/* This needs to be setup early ! -- adrian */
	/* Check if there is pidfile and daemon already running */
	check_pidfile(pidFileName);
	/* Init the event subsystem */
	eventInit();
	init_sys();

#ifndef NOBALLOC
	initBlockHeap();
#endif
	init_dlink_nodes();
	init_slink_nodes();
	initialize_message_files();
	dbuf_init();
	init_hash();
	init_ip_hash_table();	/* client host ip hash table */
	init_host_hash();	/* Host-hashtable. */
	init_client();
	init_user();
	init_channels();
	init_simbans();
	init_whowas();
	init_stats();
	init_hooks();
	initServerMask();
	newconf_init();
	read_conf_files(1);	/* cold start init conf files */
	init_uid();
	init_auth();		/* Initialise the auth code */
	init_resolver();	/* Needs to be setup before the io loop */
	init_reject();		/* Set up the reject code. */
	setup_umodesys();	/* Set up the usermode system. */

	if(testing_conf)
		fprintf(stderr, "\nBeginning config test\n");

#ifdef HAVE_LIBCRYPTO
	bio_spare_fd = save_spare_fd("SSL private key validation");
#endif /* HAVE_LIBCRYPTO */

	initialize_global_set_options();

	if(ServerInfo.name == NULL)
	{
		fprintf(stderr, "ERROR: No server name specified in serverinfo block.\n");
		ilog(L_CRIT, "No server name specified in serverinfo block.");
		exit(EXIT_FAILURE);
	}
	strlcpy(me.name, ServerInfo.name, sizeof(me.name));

	/* serverinfo{} description must exist.  If not, error out. */
	if(ServerInfo.description == NULL)
	{
		fprintf(stderr, "ERROR: No server description specified in serverinfo block.\n");
		ilog(L_CRIT, "ERROR: No server description specified in serverinfo block.");
		exit(EXIT_FAILURE);
	}
	strlcpy(me.info, ServerInfo.description, sizeof(me.info));

	if(testing_conf)
	{
		fprintf(stderr, "\nConfig testing complete.\n");
		fflush(stderr);
		exit(EXIT_SUCCESS);
	}

	me.from = &me;
	me.servptr = &me;

	SetMe(&me);
	make_server(&me);

	strlcpy(me.serv->up, me.name, sizeof(me.serv->up));
	me.lasttime = me.since = me.firsttime = CurrentTime;
	hash_add_client(&me);

	/* add ourselves to global_serv_list */
	dlinkAdd(&me, make_dlink_node(), &global_serv_list);

#ifndef STATIC_MODULES
	if(chdir(MODPATH))
	{
		ilog(L_CRIT, "Could not load core modules. Terminating!");
		exit(EXIT_FAILURE);
	}
	mod_set_base();
	load_all_modules(1);
	load_core_modules(1);
	/* Go back to DPATH after checking to see if we can chdir to MODPATH */
	chdir(ConfigFileEntry.dpath);
#else
	load_all_modules(1);
#endif

	/* we're booted, so rebuild the conf tables properly, under 
	 * newconf, this is needed or we get duplicates
	 *		--nenolod
	 */
	read_conf_files(0);	
	init_isupport();

	write_pidfile(pidFileName);

	ilog(L_NOTICE, "Server Ready");

	eventAddIsh("cleanup_tklines", cleanup_tklines, NULL, CLEANUP_TKLINES_TIME);

	/* We want try_connections to be called as soon as possible now! -- adrian */
	/* No, 'cause after a restart it would cause all sorts of nick collides */
	eventAddIsh("try_connections", try_connections, NULL, STARTUP_CONNECTIONS_TIME);

	/* Setup the timeout check. I'll shift it later :)  -- adrian */
	eventAddIsh("comm_checktimeouts", comm_checktimeouts, NULL, 1);

	if(splitmode)
		eventAddIsh("check_splitmode", check_splitmode, NULL, 60);

	ServerRunning = 1;
	io_loop();
	return (0);
}

void
mode_sort(char *str)
{
	char temp;
	int x, y;

	for(x = 0; x < (strlen(str) - 1); x++)
	{
		for(y = x + 1; y < strlen(str); y++)
		{
			if(isupper(str[y]) && islower(str[x]))
				continue;
			if((islower(str[y]) && isupper(str[x])) || (str[y] < str[x]))
			{
				temp = str[x];
				str[x] = str[y];
				str[y] = temp;
			}
		}
	}
}
