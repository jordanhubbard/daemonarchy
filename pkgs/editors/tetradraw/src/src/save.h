#ifndef _SAVE_H
#define _SAVE_H

int save_ansi(canvas *, FILE *);
int save_c(canvas *, FILE *);
int save_ascii(canvas *, FILE *);
int save_bin(canvas *, FILE *);
int save_cls(FILE *);
void save_file(canvas *);

#endif
