CALL ..\..\..\makefiles\create_git_header.cmd git.h
@ECHO ON
g++ -o cnq3texfix.exe main.cpp -O2 -lShlwapi
