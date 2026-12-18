/* Socket operations on the small integer indices used by fd_table. */
#ifndef INCLUDED_ircd_socket_h
#define INCLUDED_ircd_socket_h

#ifdef _WIN32
int win_socket_index(SOCKET handle);
SOCKET win_socket_handle(int fd);
int win_socket_result(int result);
int win_socket_errno(int error);
void win_socket_close(int fd);

#define irc_socket(...) win_socket_index(socket(__VA_ARGS__))
#define irc_accept(fd, ...) win_socket_index(accept(win_socket_handle(fd), __VA_ARGS__))
#define irc_socket_close win_socket_close
#define socket_call(fn, fd, ...) win_socket_result(fn(win_socket_handle(fd), __VA_ARGS__))
#else
#define irc_socket socket
#define irc_accept accept
#define irc_socket_close close
#define socket_call(fn, fd, ...) fn(fd, __VA_ARGS__)
#endif

#endif
