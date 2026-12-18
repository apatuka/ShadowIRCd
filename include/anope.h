/* Local Anope 2.0 link using its stock charybdis module. */
#ifndef SHADOW_ANOPE_H
#define SHADOW_ANOPE_H

struct Client;
struct ConfItem;
int anope_enabled(void);
int anope_peer_matches(struct Client *, struct ConfItem *, const char *);
int anope_handshake(struct Client *, int, char **);
int anope_reserved(const char *);
int anope_message(struct Client *, const char *, const char *, int);
int anope_alias(struct Client *, const char *, const char *);
void anope_encap(struct Client *, struct Client *, int, char **);
void anope_disconnect(void);

#endif
