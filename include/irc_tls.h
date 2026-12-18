#ifndef SHADOW_IRC_TLS_H
#define SHADOW_IRC_TLS_H
struct Listener;
int tls_configure(const char *certificate, const char *key);
void tls_accept_client(int fd, struct Listener *listener);
void tls_close(int fd);
int tls_read(int fd, void *buf, int len);
int tls_pending(int fd);
int tls_write(int fd, const void *buf, int len);
#endif
