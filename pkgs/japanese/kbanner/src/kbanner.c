/* Kanji Banner Version 2.1 by Koichi Yasuoka, October 15, 1993 */

#include <stdio.h>

extern char *malloc();
extern unsigned short
         font21[],font22[],font23[],font24[],font25[],font26[],font27[],
font28[],
font30[],font31[],font32[],font33[],font34[],font35[],font36[],font37[],
font38[],font39[],font3a[],font3b[],font3c[],font3d[],font3e[],font3f[],
font40[],font41[],font42[],font43[],font44[],font45[],font46[],font47[],
font48[],font49[],font4a[],font4b[],font4c[],font4d[],font4e[],font4f[],
font50[],font51[],font52[],font53[],font54[],font55[],font56[],font57[],
font58[],font59[],font5a[],font5b[],font5c[],font5d[],font5e[],font5f[],
font60[],font61[],font62[],font63[],font64[],font65[],font66[],font67[],
font68[],font69[],font6a[],font6b[],font6c[],font6d[],font6e[],font6f[],
font70[],font71[],font72[],font73[],font74[];

unsigned short *font[]={
       font21,font22,font23,font24,font25,font26,font27,
font28,  NULL,  NULL,  NULL,  NULL,  NULL,  NULL,  NULL,
font30,font31,font32,font33,font34,font35,font36,font37,
font38,font39,font3a,font3b,font3c,font3d,font3e,font3f,
font40,font41,font42,font43,font44,font45,font46,font47,
font48,font49,font4a,font4b,font4c,font4d,font4e,font4f,
font50,font51,font52,font53,font54,font55,font56,font57,
font58,font59,font5a,font5b,font5c,font5d,font5e,font5f,
font60,font61,font62,font63,font64,font65,font66,font67,
font68,font69,font6a,font6b,font6c,font6d,font6e,font6f,
font70,font71,font72,font73,font74,  NULL,  NULL,  NULL,
  NULL,  NULL,  NULL,  NULL,  NULL,  NULL,  NULL
};

int table[]={
	 0x212a,0x2149,0x2174,0x2170,0x2173,0x2175,0x2147,
  0x214a,0x214b,0x2176,0x215c,0x2124,0x215d,0x2125,0x213f,
  0x2330,0x2331,0x2332,0x2333,0x2334,0x2335,0x2336,0x2337,
  0x2338,0x2339,0x2127,0x2128,0x2163,0x2161,0x2164,0x2129,
  0x2177,0x2341,0x2342,0x2343,0x2344,0x2345,0x2346,0x2347,
  0x2348,0x2349,0x234a,0x234b,0x234c,0x234d,0x234e,0x234f,
  0x2350,0x2351,0x2352,0x2353,0x2354,0x2355,0x2356,0x2357,
  0x2358,0x2359,0x235a,0x214e,0x2140,0x214f,0x2130,0x2132,
  0x2146,0x2361,0x2362,0x2363,0x2364,0x2365,0x2366,0x2367,
  0x2368,0x2369,0x236a,0x236b,0x236c,0x236d,0x236e,0x236f,
  0x2370,0x2371,0x2372,0x2373,0x2374,0x2375,0x2376,0x2377,
  0x2378,0x2379,0x237a,0x2150,0x2143,0x2151,0x2141,0x2121,
  0x2121,0x2123,0x2156,0x2157,0x2122,0x2126,0x2572,0x2521,
  0x2523,0x2525,0x2527,0x2529,0x2563,0x2565,0x2567,0x2543,
  0x213c,0x2522,0x2524,0x2526,0x2528,0x252a,0x252b,0x252d,
  0x252f,0x2531,0x2533,0x2535,0x2537,0x2539,0x253b,0x253d,
  0x253f,0x2541,0x2544,0x2546,0x2548,0x254a,0x254b,0x254c,
  0x254d,0x254e,0x254f,0x2552,0x2555,0x2558,0x255b,0x255e,
  0x255f,0x2560,0x2561,0x2562,0x2564,0x2566,0x2568,0x2569,
  0x256a,0x256b,0x256c,0x256d,0x256f,0x2573,0x212b,0x212c
};

int landscape,small,column,col,mime,encoding,bufindex,buflength;
unsigned short **image;
int buf[16];

int b_encoding[]={
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
  52,53,54,55,56,57,58,59,60,61,-1,-1,-1,64,-1,-1,
  -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
  15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
  -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
  41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
};

#define USAGE {\
  fprintf(stderr,"Usage: %s [-l|-numofcol] [-s] [-m] [file]\n",com);\
  exit(1);\
}

main(argc,argv)
int argc;
char *argv[];
{
  char *com;
  FILE *src;
  landscape=small=mime=encoding=bufindex=buflength=0;
  column=1;
  com=(*argv);
  argc--;
  argv++;
  while(argc){
    if((*argv)[0]!='-')
      break;
    if((*argv)[1]=='l'){
      landscape=1;
      argc--;
      argv++;
    }
    else if((*argv)[1]=='s'){
      small=1;
      argc--;
      argv++;
    }
    else if((*argv)[1]=='m'){
      mime=1;
      argc--;
      argv++;
    }
    else if((((*argv)[1])>='1')&&((*argv)[1]<='9')){
      column=atoi(&((*argv)[1]));
      argc--;
      argv++;
    }
    else
      USAGE
  }
  if(landscape)
    column=1;
  if((image=(unsigned short**)malloc(sizeof(unsigned short*)*column))==NULL){
    fprintf(stderr,"%s: Not enough memory\n",com);
    exit(1);
  }
  if(argc==0){
    kbanner(stdin);
    exit(0);
  }
  while(argc){
    if(src=fopen(*argv,"r")){
      kbanner(src);
      fclose(src);
    }
    else
      fprintf(stderr,"%s: Cannot open %s\n",com,*argv);
    argc--;
    argv++;
  }
  exit(0);
}

kbanner(fp)
FILE *fp;
{
  int i,j;
  int kanji,euc;
  col=kanji=0;
  euc=1;
  while((i=kgetchar(fp))!=EOF){
    SJIS_KANA_HALF:
    if(i>127){
      if(euc){
	i&=127;
	j=kgetchar(fp);
	if(i>32&&j>127){
	  kputchar(i*256+(j&127));
	  continue;
	}
	euc=0;
      }
      else{
        i&=127;
	j=kgetchar(fp);
      }
      if(i<32){
        if(j<159)
	  kputchar(i*512+j+0x1ee1-(j>127));
	else
	  kputchar(i*512+j+0x1f82);
      }
      else if(i>95){
	if(j<159)
	  kputchar(i*512+j-0x611f-(j>127));
	else
	  kputchar(i*512+j-0x607e);
      }
      else{
	kputchar(table[i+63]);
	i=j;
	goto SJIS_KANA_HALF;
      }
    }
    else if(i==27){
      switch(kgetchar(fp)){
	case '$': kanji=1; kgetchar(fp); break;
	case '(': kanji=0; kgetchar(fp); break;
      }
    }
    else if(i<33)
      kputchar(0x2121);
    else if(kanji)
      kputchar(i*256+kgetchar(fp));
    else
      kputchar(table[i-33]);
  }
  kputchar(-1);
}

kputchar(c)
unsigned int c;
{
  int i,j,k;
  if((c==-1)||(column==col)){
    if(landscape){
      if(small){
	for(i=14;i>=0;i-=2){
	  for(j=15;j>=0;j--){
	    switch((image[0][j]>>i)&3){
	      case 0: putchar(' '); break;
	      case 1: putchar(','); break;
	      case 2: putchar(39); break;
	      case 3: putchar(';'); break;
	    }
	  }
	  putchar('\n');
	}
      }
      else{
	for(i=32768;i>0;i>>=1){
	  for(j=15;j>=0;j--){
	    if(image[0][j]&i)
	      printf("##");
	    else
	      printf("  ");
	  }
	  putchar('\n');
	}
      }
    }
    else if(small){
      for(i=0;i<16;i+=2){
	for(j=0;j<col;j++){
	  for(k=32768;k>0;k>>=1){
	    if(image[j][i]&k){
	      if(image[j][i+1]&k)
	      	putchar(';');
	      else
	      	putchar(39);
	    }
	    else if(image[j][i+1]&k)
	      putchar(',');
	    else
	      putchar(' ');
	  }
	}
	putchar('\n');
      }
    }
    else{
      for(i=0;i<16;i++){
	for(j=0;j<col;j++){
	  for(k=32768;k>0;k>>=1){
	    if(image[j][i]&k)
	      printf("##");
	    else
	      printf("  ");
	  }
	}
	putchar('\n');
      }
    }
    col=0;
    if(c==-1)
      return;
  }
  if(c<0x2121||c>0x7e7e||(c&255)<33||(c&255)>127)
    image[col]=font[0];
  else if(font[(c>>8)-33]==NULL)
    image[col]=font[0];
  else
    image[col]=(&(font[(c>>8)-33][((c&255)-33)*16]));
  col++;
}

kgetchar(fp)
FILE *fp;
{
  int i,j,k,l;
  if(mime==0)
    return(fgetc(fp));
  if(bufindex<buflength)
    return(buf[bufindex++]);
  if(encoding==0){
    if((i=fgetc(fp))!='=')
      return(i);
    buflength=bufindex=0;
    while(buflength<13){
      i=buf[buflength++]=fgetc(fp);
      if(i!=(int)("=?ISO-2022-JP?"[buflength])&&i!=(int)("=?iso-2022-jp?"[buflength]))
        return('=');
    }
    i=buf[buflength++]=fgetc(fp);
    if(i!='B'&&i!='b'&&i!='Q'&&i!='q')
      return('=');
    if((buf[buflength++]=fgetc(fp))!='?')
      return('=');
    encoding=buf[buflength-2];
    buflength=bufindex=0;
  }
  if((i=fgetc(fp))==EOF){
    mime=0;
    return(EOF);
  }
  if(i=='?'){
    fgetc(fp);
    buf[0]='(';
    buf[1]='B';
    buflength=2;
    bufindex=encoding=0;
    return(27);
  }
  if(encoding=='Q'||encoding=='q'){
    switch(i){
      case '=':
	i=fgetc(fp);
	j=fgetc(fp);
	return(((((i<='9')?(i-'0'):(i-'A'+10))<<4)+((j<='9')?(j-'0'):(j-'A'+10)))&255);
      case '_':
	return(' ');
      default:
	return(i);
    }
  }
  else if(encoding=='B'||encoding=='b'){
    if((buf[4]=b_encoding[i])>=0)
      j=5;
    else
      j=4;
    while(j<8){
      if((i=fgetc(fp))==EOF){
	mime=0;
	return(EOF);
      }
      if((buf[j]=b_encoding[i])>=0)
        j++;
    }
    if(buf[6]!=64){
      buf[0]=((buf[5]&15)<<4)|((buf[6]&60)>>2);
      if(buf[7]!=64){
	buf[1]=((buf[6]&3)<<6)|buf[7];
	buflength=2;
      }
      else
	buflength=1;
    }
    else
      buflength=0;
    bufindex=0;
    return(((buf[4]&63)<<2)|((buf[5]&48)>>4));
  }
}
