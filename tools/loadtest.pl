#!/usr/bin/perl
# $Id: loadtest.pl 191 2005-04-11 19:35:42Z nenolod $

$pid = fork();
exit if $pid;
setsid;

use IO::Socket;
use Time::HiRes qw (usleep);

$sock = IO::Socket::INET->new(
		"PeerHost" => "localhost",
		"PeerPort" => "6667",
		"Blocking" => "0"
);
print $sock "USER test x x :testing bot\r\n" if ($sock);
print $sock "NICK test".int(rand(10) * 1000)."\r\n" if ($sock);

while (1) {
    $line = <$sock>;
    chop $line;
    chop $line;
    if ($line =~ /PING/) {
      $line =~ s/PING/PONG/;
      print $sock "$line\r\n";
    }
    if ($line =~ /001/) {
      print $sock "JOIN #loadtest\r\n";
    }
    usleep 25000;
}
