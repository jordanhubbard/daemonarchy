/** ised - generating integer and floating point sequences
    Copyright (C) 2009-2012  Simon Copar

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
**/

#include "tokener.h"

#include <climits>
#include <cctype>
#include <cstring>

#if DEBUG>2
void printtoken(token& tok){
  switch(tok.type){
    case TOK_NONE: printf("none "); break;
    case TOK_PAR_L:
      switch(tok.i){
        case OP_LIST: printf("{ ");break;
        case OP_ITER1: printf("[ ");break;
        case OP_ITER2: printf("( ");break;
        case OP_FUN: printf("{: ");break;
      }
      break;
    case TOK_PAR_R:
      switch(tok.i){
        case OP_LIST: printf("} ");break;
        case OP_ITER1: printf("] ");break;
        case OP_ITER2: printf(") ");break;
        case OP_FUN: printf(":} ");break;
      }
      break;
    case TOK_OP:
      if(tok.o.code==OP_MINUSSIGN)
        printf("-");
      else
        printf("%s ",tok.o.name);
      break;
    case TOK_VALUE:
      tok.f.print(stdout,"%d ","%g ");
      break;
  }
}
#endif

int get_var(const char* name){
  shared::t_namespace::iterator it=shared::varnames.find(name);
  if(it==shared::varnames.end()){
    //if it doesn't exist, leave it, doesn't matter anyway
    shared::varnames[name]=--shared::current_index;
    return shared::current_index;
  }else{
    return it->second;
  }
}

void tokenize(char* source, tokenvec& tokens){
  uint seek=0;//string position (input is already separated into lines)

  int whitespace=1;//flag if previous is whitespace

  //fprintf(stderr,"sizeof(value)=%d\n",sizeof(value));
  //fprintf(stderr,"sizeof(opid)=%d\n",sizeof(opid));
  //fprintf(stderr,"sizeof(token)=%d\n",sizeof(token));

  for(int c=source[seek];c;c=source[++seek]){
    #if DEBUG>2
    fprintf(stderr,"parser: pos %d, char '%c'\n",seek,c);
    #endif
    if(isspace(c)||(c==',')){
      whitespace=1;
      continue;
    }
    if(c=='-'){//minus
      if(tokens.empty()){//unary minus if at the beginning
	tokens.push_back(token(shared::shared_op_minus));
	goto end_of_loop;
      }
      if(whitespace&&((!isspace(source[seek+1]))&&(source[seek+1]!=',')&&(source[seek+1]!='-'))){//unary minus if preceded by space, but followed by expression
	tokens.push_back(token(shared::shared_op_minus));
	goto end_of_loop;
      }
      token last=tokens.back();
      //after opening brackets and operators that don't need right argument, this is unary minus
      if(((last.type==TOK_OP) && (last.o.asoc!=ASOC_LUNARY) && (last.o.asoc!=ASOC_BLANK))||last.type==TOK_PAR_L){
	tokens.push_back(token(shared::shared_op_minus));
	goto end_of_loop;
      }
      goto check_ops;
    }
    if(c=='/'){//minus
      if(tokens.empty()){//unary division if at the beginning
	tokens.push_back(token(shared::shared_op_inv));
	goto end_of_loop;
      }
      if(whitespace&&((!isspace(source[seek+1]))&&(source[seek+1]!=',')&&(source[seek+1]!='/'))){//unary division if preceded by space, but followed by expression
	tokens.push_back(token(shared::shared_op_inv));
	goto end_of_loop;
      }
      token last=tokens.back();
      //after opening brackets and operators that don't need right argument, this is unary minus
      if(((last.type==TOK_OP) && (last.o.asoc!=ASOC_LUNARY) && (last.o.asoc!=ASOC_BLANK))||last.type==TOK_PAR_L){
	tokens.push_back(token(shared::shared_op_inv));
	goto end_of_loop;
      }
      goto check_ops;
    }
    if(c=='+'){//plus
      if(tokens.empty())goto end_of_loop;//skip leading plus
      if(whitespace&&((!isspace(source[seek+1]))&&(source[seek+1]!=',')&&(source[seek+1]!='+')&&(source[seek+1]!='*')))goto end_of_loop;
      token last=tokens.back();
      if(((last.type==TOK_OP) && (last.o.asoc!=ASOC_LUNARY) && (last.o.asoc!=ASOC_BLANK))||last.type==TOK_PAR_L)goto end_of_loop;
      goto check_ops;
    }
    //delims
    if(c=='{' && source[seek+1]==':'){
      tokens.push_back(token(TOK_PAR_L,OP_FUN));
      seek++;
      goto end_of_loop;
    }
    if(c==':' && source[seek+1]=='}'){
      tokens.push_back(token(TOK_PAR_R,OP_FUN));
      seek++;
      goto end_of_loop;
    }
    if(c=='{'){
      tokens.push_back(token(TOK_PAR_L,OP_LIST));
      goto end_of_loop;
    }
    if(c=='}'){
      tokens.push_back(token(TOK_PAR_R,OP_LIST));
      goto end_of_loop;
    }
    if(c=='['){
      tokens.push_back(token(TOK_PAR_L,OP_ITER1));
      goto end_of_loop;
    }
    if(c==']'){
      tokens.push_back(token(TOK_PAR_R,OP_ITER1));
      goto end_of_loop;
    }
    if(c=='('){
      tokens.push_back(token(TOK_PAR_L,OP_ITER2));
      goto end_of_loop;
    }
    if(c==')'){
      tokens.push_back(token(TOK_PAR_R,OP_ITER2));
      goto end_of_loop;
    }
    //check for number
    if(isdigit(c)||(c=='.')){//a number encountered
      uint dotcount=c=='.'?1:0;
      char* currentstring=source+seek;
      seek++;
      while(isdigit(source[seek])||(!dotcount && source[seek]=='.' && ++dotcount))seek++;
      //remember what was there
      char c_temp=source[seek];
      source[seek]=0;//fake end of string
      tokens.push_back(token(value(currentstring)));//parse what was there
#if DEBUG>2
      fprintf(stderr,"parser: value string found: '%s'\n",currentstring);
#endif
      source[seek]=c_temp;//restore original string
      //we end up at the end of the read number
      seek--;//seek++ must be compensated
      goto end_of_loop;
    }
    //check for quotes and quote assignments

    if(c=='`'){
      seek++;
      tokens.push_back(token(shared::shared_op_nget));
      goto parse_ticks;
    }
    if(c=='$' && source[seek+1]=='`'){
      seek++;//include the tick in the variable name!
      tokens.push_back(token(shared::shared_op_nget));
      goto parse_ticks;
    }
    if(c=='@' && source[seek+1]=='`'){
      seek++;//include the tick in the variable name!
      tokens.push_back(token(shared::shared_op_nput));
      goto parse_ticks;
    }

    goto check_ops;
  parse_ticks:
    {
      char* currentstring=source+seek;
      char* end=currentstring;
      if(*end=='`')end++;//skip the included (invisible) quote
      end=strchr(end,'`');
      if(!end){
	fprintf(stderr,"parser: no closing quote '`' found, skipping\n");
	if(*currentstring!='`')seek--;//revert if fail
	goto end_of_loop;
      }
      seek=end-source;
      *end=0;//set fake end of string
      int varname=get_var(currentstring);
      tokens.push_back(token(TOK_PAR_L,OP_LIST));
      tokens.push_back(token(value((itype)varname)));
      tokens.push_back(token(TOK_PAR_R,OP_LIST));
      *end='`';//restore the end of string
      goto end_of_loop;
    }
  check_ops:
    {//parse operators
      opid o;
      uint len=findop(source+seek,o);
      if(len){
	//special case for plusminuses
	if(o.code==OP_PMX || o.code==OP_MPX){
	  if(!tokens.empty())//unary pm if at the beginning
	    if(!(whitespace&&((!isspace(source[seek+len]))&&(source[seek+len]!=',')))){//unary pm if preceded by space, but followed by expression
	    token last=tokens.back();
	    //after opening brackets and operators that don't need right argument, this is unary pm
	    if(!(((last.type==TOK_OP) && (last.o.asoc!=ASOC_LUNARY) && (last.o.asoc!=ASOC_BLANK))||last.type==TOK_PAR_L))
	  //if it's not unary, it's binary, and it must have a plus in front to work correctly
	      {
		opid oplux;
		uint lenplux=findop("+",oplux);
		tokens.push_back(token(oplux));
	      }
	    }
	}
	if(o.code==OP_DEGX){
	  if(tokens.empty()){//single deg if at the beginning
	    findop("deg",o);
	  }else{
	    if(whitespace){//after whitespace, it's a single
	      findop("deg",o);
	    }else{
	      token last=tokens.back();
	      //after opening brace, or after anything that requires a right argument, it's a single
	      if((last.type==TOK_PAR_L)||
		 ((last.type==TOK_OP) && (last.o.asoc!=ASOC_BLANK) && (last.o.asoc!=ASOC_LUNARY)
		  )
		 )
		findop("deg",o);
	    }
	  }
	}
	tokens.push_back(token(o));
	seek+=len-1;
	goto end_of_loop;
      }
    }
    //nothing matched
    fprintf(stderr,"parser: skipping bogus character '%c'\n",c);
  end_of_loop:
    whitespace=0;
  }
}

