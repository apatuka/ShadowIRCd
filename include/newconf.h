/* Modified 2026-12-18 for the ShadowIRCd 4.0-1 Windows and Linux port. */
/* This code is in the public domain.
 * $Nightmare: nightmare/include/config.h,v 1.32.2.2.2.2 2002/07/02 03:41:28 ejb Exp $
 * $Id: newconf.h 191 2005-04-11 19:35:42Z nenolod $
 */

#ifndef _NEWCONF_H_INCLUDED
#define _NEWCONF_H_INCLUDED

#include <sys/types.h>

#include <stdio.h>

#include "client.h"
#include "tools.h"

struct ConfEntry;

struct TopConf
{
  char *tc_name;
  int (*tc_sfunc) (struct TopConf *);
  int (*tc_efunc) (struct TopConf *);
  dlink_list tc_items;
};

#define CF_QSTRING	0x01
#define CF_INT		0x02
#define CF_STRING	0x03
#define CF_TIME		0x04
#define CF_YESNO	0x05
#define CF_LIST		0x06
#define CF_ONE		0x07

#define CF_MTYPE	0xFF

#define CF_FLIST	0x1000
#define CF_MFLAG	0xFF00

typedef struct conf_parm_t_stru
{
  struct conf_parm_t_stru *next;
  int type;
  union
  {
    char *string;
    int number;
    struct conf_parm_t_stru *list;
  }
  v;
}
conf_parm_t;


struct ConfEntry
{
  char *cf_name;
  int cf_type;
  void (*cf_func) (void *);
};

struct mode_table
{
  const char *name;
  int mode;
};

extern struct TopConf *conf_cur_block;
extern char           *conf_cur_block_name;
extern char           *class_name;

int read_config (char *);
int add_top_conf  (const char *, int (*) (struct TopConf *),
                   int (*) (struct TopConf *));
int remove_top_conf (const char *);
int add_conf_item (const char *, const char *, int, void (*)(void *));
int remove_conf_item (const char *, const char *);
void conf_report_error (const char *, ...);
void newconf_init (void);
void conf_transport_begin(void);
void conf_transport_finish(int cold);
int conf_start_block (const char *, const char *);
int conf_end_block (struct TopConf *);
int conf_call_set (struct TopConf *, const char *, conf_parm_t *, int);
void register_flag (struct mode_table *, char *, int);

#endif
