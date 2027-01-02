typedef struct vrfile
{
	char *filename;
	long offset;
	long size;
	int tempfile;
	struct vrfile *next;
}
VRFILE;

void vrfile_list (void);
void vrfile_add (VRFILE * new);
void vrfile_chk (VRFILE * vrptr, CONFIG * conf);
void vrfile_cleanup (int retval);
void vrfile_split (VRFILE * vrptr, char *tmp);
