/*	cpmio.h	1.4	83/05/13	*/
#define INTSIZE 32  /* number of bits per integer on this particular machine */
extern	int fid;
extern  struct directory {
	char status;		/* status of this entry; equals 0xe5 if */
				/* free to use, otherwise contains the */
				/* user number (owner) (0 - 15)	*/
	char name[8];		/* File name, padded with blanks */
	char ext[3];		/* file name extension, padded with blanks */
	char extno;		/* extent number */
	char notused[2];	/* unused */
	char blkcnt;		/* record count, number of 128 byte records */
				/* in this extent */
	char pointers[16];	/* pointers to the individual blocks */
	} *dirbuf;

#define CPMSECSIZ 128		/* number of bytes per sector in CP/M terms */

#define blockno(i) (use16bitptrs?					\
		    (0xff & (int)fptr->c_dirp->pointers[2*(i)]) +	\
		    ((0xff & (int)fptr->c_dirp->pointers[2*(i)+1]) << 8): \
		    0xff & (int)fptr->c_dirp->pointers[i])

extern int	dflag, cflag, iflag, tflag;
extern int	blksiz;	
extern int	tracks;
extern int	maxdir;
			
extern int	seclth;
extern int	sectrk;
extern int	skew;	
extern int	restrk;		/* reserved tracks (for system) */

extern int	*bitmap, *skewtab;
extern int 	bm_size;
extern int	use16bitptrs;

#include "cpmfio.h"

int ffc(long, int, int);
int alloc(void);
void dbmap(char *);
int blks_used(void);
void build_bmap(void);
int getblock(int, char[], int);
int putblock(int, char[], int);
int putpsect(int, int, char[]);
int getpsect(int, int, char[]);
int initcpm(char *);
int c_close(C_FILE *);
C_FILE *c_creat(char *, char *, int);
void dispdir(void);
void getdir(void);
void savedir(void);
int searchdir(char *, char *);
int creext(int);
int getnext(C_FILE *);
int c_fillbuf(C_FILE *);
int c_flush(C_FILE *);
int c_flsbuf(int, C_FILE *);
int c_write(C_FILE *, char *, int);
int cmdinp(char[]);
int chkcmd(char *);
void help(void);
int namesep(char[], char[], char[]);
void clean(char[], int);
C_FILE *c_open(char *, char *, int);
void fnfound(char[], char[]);
void copyc(char[], int);
void copy(char[], char[], int);
void copytext(C_FILE *, FILE *);
void copybin(C_FILE *, FILE *);
void usage(void);
long number(long);
void gen_sktab(void);
int interact(void);
void intrpt(int);
void pip(char[], int);
void pipc(char[], char[], int);
void piptext(C_FILE *, FILE *);
void pipbin(C_FILE *, FILE *);
void delete(char *);
void dump(char[]);
void hexdump(C_FILE *);
void printline(FILE *, int[], int);
int Rename(char *);
