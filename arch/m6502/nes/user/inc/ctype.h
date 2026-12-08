/* ctype.h for the commands on the NES (rt.c, in the ROM) */
#ifndef _NES_CTYPE_H
#define _NES_CTYPE_H
int isdigit(int c);
int isalpha(int c);
int isalnum(int c);
int isspace(int c);
int isupper(int c);
int islower(int c);
int isxdigit(int c);
int isprint(int c);
int isgraph(int c);
int iscntrl(int c);
int ispunct(int c);
int toupper(int c);
int tolower(int c);
#endif
