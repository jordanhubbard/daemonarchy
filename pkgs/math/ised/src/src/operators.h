static opid local_ops[]={

	{("!"),OP_FACT	,9,ASOC_LUNARY},	//0
	{("#"),OP_HASH	,8,ASOC_RUNARY},	//1
	{("$"),OP_TAKE	,10,ASOC_RUNARY},	//2
	{("%"),OP_MOD	,5,ASOC_LINFIX},	//3
	{("&"),OP_AND	,3,ASOC_LINFIX},	//4
	{("*"),OP_MUL	,5,ASOC_LINFIX},	//5
	{("+"),OP_PLUS	,4,ASOC_LINFIX},	//6
	{("-"),OP_MINUS	,4,ASOC_LINFIX},	//7
	{("/"),OP_DIV	,5,ASOC_LINFIX},	//8
	{("<"),OP_LT	,1,ASOC_LINFIX},	//9
	{("="),OP_EQUALS	,1,ASOC_LINFIX},	//10
	{(">"),OP_GT	,1,ASOC_LINFIX},	//11
	{("?"),OP_MASK	,8,ASOC_RUNARY},	//12
	{("@"),OP_PUT	,10,ASOC_RBINARY},	//13
	{("D"),OP_DOUBLE	,8,ASOC_RUNARY},	//14
	{("E"),OP_EVEN	,8,ASOC_RUNARY},	//15
	{("F"),OP_FACTOR	,8,ASOC_RUNARY},	//16
	{("I"),OP_INTEGER	,8,ASOC_RUNARY},	//17
	{("N"),OP_NEGATIVE	,8,ASOC_RUNARY},	//18
	{("O"),OP_ODD	,8,ASOC_RUNARY},	//19
	{("P"),OP_POSITIVE	,8,ASOC_RUNARY},	//20
	{("Q"),OP_SYSCALL	,10,ASOC_RUNARY},	//21
	{("S"),OP_SORT	,8,ASOC_RUNARY},	//22
	{("U"),OP_UNIQUE	,8,ASOC_RUNARY},	//23
	{("X"),OP_PRIME	,8,ASOC_RUNARY},	//24
	{("Y"),OP_ZIP	,3,ASOC_LINFIX},	//25
	{("Z"),OP_ZILCH	,8,ASOC_RUNARY},	//26
	{("\\"),OP_WITHOUT	,3,ASOC_LINFIX},	//27
	{("^"),OP_POW	,6,ASOC_RINFIX},	//28
	{("_"),OP_INDEX	,7,ASOC_LINFIX},	//29
	{("c"),OP_NCK	,7,ASOC_RINFIX},	//30
	{("d"),OP_FLOAT	,8,ASOC_RUNARY},	//31
	{("e"),OP_FLE	,11,ASOC_RINFIX},	//32
	{("f"),OP_FRAC	,8,ASOC_RUNARY},	//33
	{("i"),OP_INT	,8,ASOC_RUNARY},	//34
	{("n"),OP_N	,12,ASOC_BLANK},	//35
	{("r"),OP_ROUND	,8,ASOC_RUNARY},	//36
	{("x"),OP_X	,12,ASOC_BLANK},	//37
	{("|"),OP_OR	,2,ASOC_LINFIX},	//38
	{("~"),OP_REVERSE	,8,ASOC_RUNARY},	//39

	{("#_"),OP_COUNT	,8,ASOC_RBINARY},	//40
	{("%%"),OP_XMOD	,5,ASOC_LINFIX},	//41
	{("**"),OP_XMUL	,5,ASOC_LINFIX},	//42
	{("+*"),OP_FOLD	,5,ASOC_LINFIX},	//43
	{("++"),OP_XPLUS	,4,ASOC_LINFIX},	//44
	{("--"),OP_XMINUS	,4,ASOC_LINFIX},	//45
	{("//"),OP_XDIV	,5,ASOC_LINFIX},	//46
	{(":%"),OP_MMOD	,5,ASOC_LINFIX},	//47
	{(":*"),OP_MMUL	,5,ASOC_LINFIX},	//48
	{(":+"),OP_PPLUS	,4,ASOC_LINFIX},	//49
	{(":-"),OP_MMINUS	,4,ASOC_LINFIX},	//50
	{(":/"),OP_DDIV	,5,ASOC_LINFIX},	//51
	{("::"),OP_FCALL	,8,ASOC_RINFIX},	//52
	{(":<"),OP_LLT	,1,ASOC_LINFIX},	//53
	{(":>"),OP_GGT	,1,ASOC_LINFIX},	//54
	{(":^"),OP_PPOW	,6,ASOC_RINFIX},	//55
	{("<<"),OP_SHL	,7,ASOC_LINFIX},	//56
	{("<="),OP_LEQ	,1,ASOC_LINFIX},	//57
	{("<>"),OP_NEQ	,1,ASOC_LINFIX},	//58
	{("=="),OP_EQ	,1,ASOC_LINFIX},	//59
	{(">="),OP_GEQ	,1,ASOC_LINFIX},	//60
	{(">>"),OP_SHR	,7,ASOC_LINFIX},	//61
	{("?_"),OP_INDEXOF	,8,ASOC_RBINARY},	//62
	{("@!"),OP_VNRM	,8,ASOC_RUNARY},	//63
	{("@*"),OP_OTIMES	,8,ASOC_RUNARY},	//64
	{("@+"),OP_OPLUS	,8,ASOC_RUNARY},	//65
	{("@:"),OP_DOT	,5,ASOC_LINFIX},	//66
	{("@="),OP_VLEN	,8,ASOC_RUNARY},	//67
	{("@^"),OP_CROSS	,6,ASOC_RINFIX},	//68
	{("S_"),OP_SORTINDEX	,8,ASOC_RUNARY},	//69
	{("aa"),OP_AA	,12,ASOC_BLANK},	//70
	{("bj"),OP_BESJ	,8,ASOC_RBINARY},	//71
	{("by"),OP_BESY	,8,ASOC_RBINARY},	//72
	{("e^"),OP_EXP	,6,ASOC_RUNARY},	//73
	{("mp"),OP_MP	,12,ASOC_BLANK},	//74
	{("pd"),OP_PD	,8,ASOC_RUNARY},	//75
	{("pi"),OP_PI	,12,ASOC_BLANK},	//76
	{("pm"),OP_PM	,12,ASOC_BLANK},	//77
	{("px"),OP_PX	,8,ASOC_RBINARY},	//78
	{("pz"),OP_PZ	,8,ASOC_RUNARY},	//79
	{("zp"),OP_ZP	,8,ASOC_RUNARY},	//80
	{("|&"),OP_XOR	,3,ASOC_LINFIX},	//81

	{("#__"),OP_HIST	,8,ASOC_RBINARY},	//82
	{(":::"),OP_FITER	,8,ASOC_RINFIX},	//83
	{(":<="),OP_LLEQ	,1,ASOC_LINFIX},	//84
	{(":<>"),OP_NNEQ	,1,ASOC_LINFIX},	//85
	{(":=="),OP_EEQ	,1,ASOC_LINFIX},	//86
	{(":>="),OP_GGEQ	,1,ASOC_LINFIX},	//87
	{("@::"),OP_FMAP	,8,ASOC_RINFIX},	//88
	{("abs"),OP_ABS	,8,ASOC_RUNARY},	//89
	{("acs"),OP_ACOS	,8,ASOC_RUNARY},	//90
	{("asn"),OP_ASIN	,8,ASOC_RUNARY},	//91
	{("atn"),OP_ATAN	,8,ASOC_RUNARY},	//92
	{("avg"),OP_OMEAN	,8,ASOC_RUNARY},	//93
	{("cbt"),OP_CBRT	,8,ASOC_RUNARY},	//94
	{("cos"),OP_COS	,8,ASOC_RUNARY},	//95
	{("deg"),OP_DEG	,12,ASOC_BLANK},	//96
	{("emc"),OP_EMC	,12,ASOC_BLANK},	//97
	{("exp"),OP_EXP	,8,ASOC_RUNARY},	//98
	{("gcd"),OP_GCD	,8,ASOC_RUNARY},	//99
	{("lcm"),OP_LCM	,8,ASOC_RUNARY},	//100
	{("log"),OP_LOG	,8,ASOC_RUNARY},	//101
	{("max"),OP_MAX	,8,ASOC_RUNARY},	//102
	{("min"),OP_MIN	,8,ASOC_RUNARY},	//103
	{("nrm"),OP_ONORM	,8,ASOC_RBINARY},	//104
	{("phi"),OP_EFI	,8,ASOC_RUNARY},	//105
	{("ran"),OP_RAND	,8,ASOC_RUNARY},	//106
	{("sin"),OP_SIN	,8,ASOC_RUNARY},	//107
	{("sqt"),OP_SQRT	,8,ASOC_RUNARY},	//108
	{("tan"),OP_TAN	,8,ASOC_RUNARY},	//109
	{("var"),OP_OVAR	,8,ASOC_RUNARY},	//110

	{("acos"),OP_ACOS	,8,ASOC_RUNARY},	//111
	{("asin"),OP_ASIN	,8,ASOC_RUNARY},	//112
	{("atan"),OP_ATAN	,8,ASOC_RUNARY},	//113
	{("cbrt"),OP_CBRT	,8,ASOC_RUNARY},	//114
	{("sqrt"),OP_SQRT	,8,ASOC_RUNARY},	//115
};

static opid* local_ops_slices[OPS_LEN_MAX+1]={
	0,
	local_ops+0,
	local_ops+40,
	local_ops+82,
	local_ops+111 
};

static uint local_ops_lens[OPS_LEN_MAX+1]={
	0,40,42,29,5
};
