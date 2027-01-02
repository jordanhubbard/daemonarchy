
/*
 * PROTOTYPES - MACHINE GENERATED, DO NOT EDIT
 *
 */


/*
 * include.c
 *
 */

Prototype void IncludeFile(const char *fileName);
Prototype INode	*CurINode;
Prototype const char *getToken(INode *in, int expand);
Prototype const char *expToken(Depend *dep, INode *in, const char *ptr, int mode);

/*
 * list.c
 *
 */

Prototype void InitList(List *list);
Prototype void *MakeNode(const char *name, int size, int value);
Prototype void *CopyNode(Node *node);
Prototype void AddHead(List *list, Node *node);
Prototype void AddTail(List *list, Node *node);
Prototype void InsertAfter(List *list, Node *lnode, Node *node);
Prototype void InsertBefore(List *list, Node *lnode, Node *node);
Prototype void DelNode(List *list, Node *node);
Prototype void *RemHead(List *list);
Prototype void *RemTail(List *list);
Prototype void *GetHead(List *list);
Prototype void *GetTail(List *list);
Prototype void *GetNext(Node *node);
Prototype void *GetPrev(Node *node);

/*
 * main.c
 *
 */

Prototype List	DependList;
Prototype List	VarList;
Prototype List  DepList;
Prototype int	DebugOpt;
Prototype int	QuietOpt;
Prototype VNode	*ExtDefs;

/*
 * subs.c
 *
 */

Prototype void fatal(Node *node, const char *ctl, ...);

/*
 * var.c
 *
 */

Prototype VNode *MakeVNode(List *list, const char *vname);
Prototype void CommitVNode(VNode *vn);
Prototype int VNodeStrSize(VNode *vn);
Prototype DNode *MakeDNode(const char *vname);
Prototype Depend *MakeDepend(const char *dname, Node *rhsn, List *rhsl, List *xlist);
Prototype List *FindVar(char c, Depend *dep, const char *vname);

/*
 * wild.c
 *
 */

Prototype int  WildConvert(char *, char **, char *, char *);
