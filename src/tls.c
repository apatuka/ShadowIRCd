/* TLS for inbound clients. Do not enable the old server-link crypto code. */
#include "stdinc.h"
#include <openssl/ssl.h>
#include <openssl/err.h>
#include "irc_tls.h"
#include "listener.h"
#include "s_bsd.h"

#define TLS_QUEUE_LIMIT (128 * 1024)

struct tls_session {
    SSL *ssl;
    struct Listener *handshake_listener;
    unsigned char *queue;
    int queued;
    int retry;
    int failed;
};

static SSL_CTX *context;

/* A daemon must never prompt for a PEM password on its console. */
static int no_password(char *buf, int size, int rw, void *arg)
{
    return 0;
}

int tls_configure(const char *certificate, const char *key)
{
    SSL_CTX *next;
    ERR_clear_error();
    next = SSL_CTX_new(TLS_server_method());
    if (!next) return 0;
    SSL_CTX_set_default_passwd_cb(next, no_password);
    SSL_CTX_set_options(next, SSL_OP_NO_COMPRESSION | SSL_OP_NO_RENEGOTIATION);
    SSL_CTX_set_mode(next, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER | SSL_MODE_AUTO_RETRY);
    if (!SSL_CTX_set_min_proto_version(next, TLS1_2_VERSION) ||
        SSL_CTX_use_certificate_chain_file(next, certificate) != 1 ||
        SSL_CTX_use_PrivateKey_file(next, key, SSL_FILETYPE_PEM) != 1 ||
        SSL_CTX_check_private_key(next) != 1) {
        SSL_CTX_free(next);
        ERR_clear_error();
        return 0;
    }
    /* Existing connections retain their own reference during REHASH. */
    SSL_CTX_free(context);
    context = next;
    return 1;
}

static void release_listener(struct Listener *listener)
{
    if (--listener->ref_count == 0 && !listener->active)
        free_listener(listener);
}

void tls_close(int fd)
{
    struct tls_session *t = fd_table[fd].tls;
    if (!t) return;
    fd_table[fd].tls = NULL;
    if (t->handshake_listener)
        release_listener(t->handshake_listener);
    else if (t->ssl && !t->failed && !t->queued)
        SSL_shutdown(t->ssl);
    SSL_free(t->ssl);
    free(t->queue);
    free(t);
}

static void handshake_timeout(int fd, void *unused)
{
    fd_close(fd);
}

static void handshake(int fd, void *unused)
{
    struct tls_session *t = fd_table[fd].tls;
    int rc, error;
    ERR_clear_error();
    rc = SSL_accept(t->ssl);
    if (rc == 1) {
        struct Listener *listener = t->handshake_listener;
        comm_settimeout(fd, 0, NULL, NULL);
        t->handshake_listener = NULL;
        add_connection(listener, fd);
        release_listener(listener);
        return;
    }
    error = SSL_get_error(t->ssl, rc);
    if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE)
        comm_setselect(fd, FDLIST_SERVICE,
                       error == SSL_ERROR_WANT_READ ? COMM_SELECT_READ : COMM_SELECT_WRITE,
                       handshake, NULL, 0);
    else
        fd_close(fd);
}

void tls_accept_client(int fd, struct Listener *listener)
{
    int sock = fd;
    struct tls_session *t;
#ifdef _WIN32
    SOCKET native = win_socket_handle(fd);
    if (native > INT_MAX) {
        fd_close(fd);
        return;
    }
    sock = (int)native;
#endif
    t = fd_table[fd].tls = calloc(1, sizeof(*t));
    if (!t) {
        fd_close(fd);
        return;
    }
    t->handshake_listener = listener;
    ++listener->ref_count;
    if (!context || !(t->ssl = SSL_new(context)) || SSL_set_fd(t->ssl, sock) != 1) {
        fd_close(fd);
        return;
    }
    comm_settimeout(fd, 15000, handshake_timeout, NULL);
    handshake(fd, NULL);
}

int tls_pending(int fd)
{
    struct tls_session *t = fd_table[fd].tls;
    return t && !t->failed && SSL_pending(t->ssl) > 0;
}

int tls_read(int fd, void *buf, int len)
{
    struct tls_session *t = fd_table[fd].tls;
    int rc, error;
    if (t->failed) return 0;
    ERR_clear_error();
    rc = SSL_read(t->ssl, buf, len);
    if (rc > 0) return rc;
    error = SSL_get_error(t->ssl, rc);
    if (error == SSL_ERROR_WANT_READ) {
        errno = EAGAIN;
        return -1;
    }
    /* Never retry failed TLS I/O through the plaintext socket. */
    t->failed = error != SSL_ERROR_ZERO_RETURN;
    return 0;
}

static void tls_flush(int fd, void *unused)
{
    struct tls_session *t = fd_table[fd].tls;
    while (t->queued && !t->failed) {
        int rc;
        if (!t->retry) t->retry = t->queued;
        ERR_clear_error();
        rc = SSL_write(t->ssl, t->queue, t->retry);
        if (rc <= 0) {
            if (SSL_get_error(t->ssl, rc) == SSL_ERROR_WANT_WRITE) {
                comm_setselect(fd, FDLIST_IDLECLIENT, COMM_SELECT_WRITE, tls_flush, NULL, 0);
                return;
            }
            t->failed = 1;
            socket_call(shutdown, fd, 2);
            return;
        }
        t->queued -= rc;
        t->retry = 0;
        if (t->queued) memmove(t->queue, t->queue + rc, t->queued);
    }
    free(t->queue);
    t->queue = NULL;
}

/* Retain the exact outstanding write until OpenSSL accepts it. */
int tls_write(int fd, const void *buf, int len)
{
    struct tls_session *t = fd_table[fd].tls;
    unsigned char *queue;
    if (t->failed || len <= 0) return -1;
    if (len > TLS_QUEUE_LIMIT - t->queued ||
        !(queue = realloc(t->queue, t->queued + len))) {
        t->failed = 1;
        socket_call(shutdown, fd, 2);
        return -1;
    }
    t->queue = queue;
    memcpy(queue + t->queued, buf, len);
    t->queued += len;
    if (!t->retry) tls_flush(fd, NULL);
    return t->failed ? -1 : len;
}
