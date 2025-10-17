#!/bin/sh

../../../makefiles/create_git_header.sh git.h
g++ -o cnq3texfix main.cpp -O2 -lc
