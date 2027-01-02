#define PORTLOG 1
#define NOPORTLOG 0

extern const char *prompt1;
extern const char *prompt2;
int port_open (char *filestr);
void port_init (int fd);
void port_send (int fd, char *str, int len, int log);
int port_readline (int fd, char *buf);
void port_readflush (int fd);
void port_flush (int fd);
void port_getpmon (int fd, char *buf);
void port_log (char *str, int len);
