#!/bin/sh
mv m_$1.c $1.c
cvs remove m_$1.c
cvs add $1.c
