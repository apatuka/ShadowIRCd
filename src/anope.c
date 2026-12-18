/* Protocol differences specific to a local Anope link. Anope owns the
 * accounts, channel registrations, access lists and bot configuration. */
#include "stdinc.h"
#include "anope.h"
#include "client.h"
#include "common.h"
#include "ircd.h"
#include "s_conf.h"
#include "hash.h"
#include "irc_string.h"
#include "numeric.h"
#include "packet.h"
#include "send.h"
#include "umodes.h"

static const struct {
    const char *nick;
    const char *alias;
} services[] = {
    {"NickServ", "NS"}, {"ChanServ", "CS"}, {"BotServ", "BS"}, {NULL, NULL}
};

/* Short-lived holds set by NickServ after enforcing a protected name. */
static struct {
    char nick[NICKLEN];
    time_t until;
} holds[256];

int anope_enabled(void)
{
    dlink_node *node;
    DLINK_FOREACH(node, server_items.head) {
        struct AccessItem *item = map_to_conf(node->data);
        if (item->anope_sid[0])
            return 1;
    }
    return 0;
}

int anope_peer_matches(struct Client *peer, struct ConfItem *conf, const char *name)
{
    struct AccessItem *item = map_to_conf(conf);
    return item->anope_sid[0] &&
        !strcmp(peer->localClient->sockhost, "127.0.0.1") &&
        !irccmp(conf->name, name) && !strcmp(item->anope_sid, peer->id);
}

/* Select the wire format only. check_server still authenticates the password
 * against the same connect block before accepting any server commands. */
int anope_handshake(struct Client *peer, int parc, char **parv)
{
    dlink_node *node;
    if (!HasID(&me) || !HasID(peer) || !strcmp(me.id, peer->id) ||
        hash_find_id(peer->id) || strcmp(parv[2], "1") ||
        parc != 6 || strcmp(parv[3], peer->id) || strcmp(parv[4], "+"))
        return 0;
    DLINK_FOREACH(node, server_items.head) {
        if (anope_peer_matches(peer, node->data, parv[1])) {
            peer->localClient->anope = 1;
            return 1;
        }
    }
    return 0;
}

static const char *service_name(const char *name, size_t length)
{
    int i;
    for (i = 0; services[i].nick; i++)
        if (strlen(services[i].nick) == length && !ircncmp(services[i].nick, name, length))
            return services[i].nick;
    return NULL;
}

int anope_reserved(const char *nick)
{
    size_t i;
    if (!anope_enabled())
        return 0;
    if (service_name(nick, strlen(nick)))
        return 1;
    for (i = 0; i < sizeof(holds)/sizeof(*holds); i++)
        if (holds[i].until > CurrentTime && !irccmp(nick, holds[i].nick))
            return 1;
    return 0;
}

static void deliver(struct Client *client, const char *nick, const char *text, int notice)
{
    struct Client *target = find_client(nick);
    if (!IsFloodDone(client))
        flood_endgrace(client);
    if (!target || !IsPerson(target) || !MyConnect(target->from) ||
        !target->from->localClient->anope || !IsServer(target->from)) {
        if (!notice)
            sendto_one(client, ":%s 440 %s %s :Services are currently unavailable",
                       me.name, client->name, nick);
        return;
    }
    if (!notice)
        sendto_one(target->from, ":%s PRIVMSG %s :%s", ID(client), nick,
                   EmptyString(text) ? "HELP" : text);
}

int anope_alias(struct Client *client, const char *command, const char *text)
{
    int i;
    for (i = 0; services[i].nick; i++) {
        if (!irccmp(command, services[i].alias) || !irccmp(command, services[i].nick)) {
            if (!anope_enabled())
                return 0;
            while (text && *text == ' ')
                text++;
            deliver(client, services[i].nick, text && *text == ':' ? text + 1 : text, 0);
            return 1;
        }
    }
    return 0;
}

int anope_message(struct Client *client, const char *targets, const char *text, int notice)
{
    const char *p = targets;
    if (!anope_enabled())
        return 0;
    while (*p) {
        size_t n = strcspn(p, ",");
        const char *nick = service_name(p, n);
        if (nick) {
            /* Do not forward a service password to additional recipients. */
            if (p == targets && !p[n])
                deliver(client, nick, text, notice);
            else if (!notice)
                sendto_one(client, ":%s NOTICE %s :Message IRC services separately",
                           me.name, client->name);
            return 1;
        }
        p += n;
        if (*p)
            p++;
    }
    return 0;
}

static void identify(struct Client *client, int login)
{
    if (!!IsIdentified(client) == login)
        return;
    if (login)
        SetUmode(client, UMODE_IDENTIFY);
    else
        ClearUmode(client, UMODE_IDENTIFY);
    sendto_one(client, ":%s MODE %s :%s", me.name, client->name, login ? "+e" : "-e");
}

static int valid_nick(const char *nick)
{
    const char *p;
    if (!*nick || strlen(nick) >= NICKLEN || IsDigit(*nick) || *nick == '-')
        return 0;
    for (p = nick; *p; p++)
        if (!IsNickChar(*p))
            return 0;
    return 1;
}

static void nick_delay(const char *nick, long seconds)
{
    size_t i, slot = 0;
    if (!valid_nick(nick))
        return;
    for (i = 0; i < sizeof(holds)/sizeof(*holds); i++) {
        if (!irccmp(nick, holds[i].nick)) {
            slot = i;
            break;
        }
        if (holds[i].until < holds[slot].until)
            slot = i;
    }
    if (seconds <= 0 && irccmp(nick, holds[slot].nick))
        return;
    strcpy(holds[slot].nick, nick);
    holds[slot].until = seconds <= 0 ? 0 : CurrentTime + (seconds > 86400 ? 86400 : seconds);
}

void anope_encap(struct Client *peer, struct Client *source, int parc, char **parv)
{
    struct Client *target;
    if (peer != source || parc < 4 ||
        (strcmp(parv[1], "*") && irccmp(parv[1], me.name) && strcmp(parv[1], me.id)))
        return;
    if (!irccmp(parv[2], "NICKDELAY") && parc == 5) {
        nick_delay(parv[4], strtol(parv[3], NULL, 10));
        return;
    }
    target = hash_find_id(parv[3]);
    if (!target || !MyClient(target))
        return;
    if (!irccmp(parv[2], "SU") && (parc == 4 || parc == 5))
        identify(target, parc == 5 && !EmptyString(parv[4]) && strcmp(parv[4], "*"));
    else if (!irccmp(parv[2], "RSFNC") && parc == 7 &&
             (time_t)strtoll(parv[6], NULL, 10) == target->tsinfo &&
             valid_nick(parv[4]) && !anope_reserved(parv[4]) && !find_client(parv[4])) {
        target->localClient->number_of_nick_changes = 0;
        change_local_nick(target, target, parv[4]);
    }
}

void anope_disconnect(void)
{
    dlink_node *node;
    memset(holds, 0, sizeof(holds));
    DLINK_FOREACH(node, local_client_list.head) {
        struct Client *user = node->data;
        if (MyClient(user))
            identify(user, 0);
    }
}
