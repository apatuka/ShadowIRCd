#!/usr/bin/perl
use Time::HiRes qw (usleep);
$spawncount = 0;
while ($spawncount < 500) {
  system("./loadtest.pl &");
  $spawncount++;
  print "$spawncount\n";
  usleep 1000;
}
