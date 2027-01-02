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

#include "methods.h"
#include <cstring>

#ifdef BAIRSTOW

struct poly {
  int size;
  ieee* data;
  void alloc(int n){
    data=(ieee*)malloc(n*sizeof(ieee));
  }
  void dealloc(){
    free(data);
#if DEBUG>0
    data=0;
#endif
  }
  ieee& operator[](int i){
    return data[i];
  }
};

#else

struct poly {
  int ord;
  ieee* data;
  ieee& last(){
    return data[ord];
  }
  ieee& operator[](int i){
    return data[i];
  }
  ieee operator()(ieee x){
    if(fabs(x)<1){
      ieee val=data[ord];
      for(int i = ord-1; i >= 0; --i){
	val = val*x + data[i];
      }
      return val;
    }else{
      ieee invx=1/x;
      ieee xpower=1;
      ieee val=data[0];
      for(int i=1;i<=ord;++i){
	val = val*invx + data[i];
	xpower*=x;
      }
      return xpower*val;
    }
  }
};

struct sturm {
  poly* data;
  ieee* rawdata;
  int n;
  poly& operator[](int i){
    return data[i];
  }
  void allocate(int order){
    int num=order+1;
    int full_len=(num+1)*(num+2)/2;
    data=(poly*)malloc(num*sizeof(poly));
    rawdata=(ieee*)malloc(full_len*sizeof(ieee));
    int position=0;
    for(int i=0;i<num;i++){
      data[i].data=rawdata+position;
      position+=num-i+1;
    }
  }
  void deallocate(){
    free(data);
    free(rawdata);
  }
};

#endif


#ifndef BAIRSTOW

#define HALF ((ieee)0.5)

#define MAX_ITER 512
#if VALUE==FLOAT
#define SMALL_ENOUGH 5.0e-7F
#define RELERROR 5.0e-7F
#define DOUBLEROOT_EPS 1.0e-4F
#define BISECTION_FINESSE 4.0e-7F
#define BISECT_WID_REL 1.0e-3F
#else
#define SMALL_ENOUGH 5.0e-14
#define RELERROR 5.0e-14
#define DOUBLEROOT_EPS 1.0e-9
#define BISECTION_FINESSE 4.0e-16
#define BISECT_WID_REL 1.0e-4
#endif

static int sturm_visible_roots(sturm strm, int& left, int& middle, int& right){
  left=0;
  middle=0;
  right=0;

  poly& pp=strm[0];
  ieee cof=pp.last();
  int sgn=(pp.ord&1)?-1:1;

  ieee lf_left  = cof*sgn;
  ieee lf_right = cof;
  ieee lf_mid   = pp[0];

  for (int i=1;i<=strm.n;i++){//poly* s = strm + 1; s <= strm + np; s++){
    poly& pp=strm[i];
    cof=pp.last();
    sgn=(pp.ord&1)?-1:1;

    ieee fleft=cof*sgn;

    if (lf_left == 0.0 || lf_left * fleft < 0){
      left++;
    }

    lf_left=fleft;

    ieee fright=cof;

    if (lf_right == 0.0 || lf_right * fright < 0){
      right++;
    }

    lf_right=fright;

    ieee fmid=pp[0];

    if (lf_mid == 0.0 || lf_mid * fmid < 0){
      middle++;
    }

    lf_mid=fmid;
  }

  return left-right;
}




static int sturm_modp(poly& u, poly& v, poly& r){
  //copy polynomial (ostanek = original)
  r.ord = u.ord;
  memcpy(r.data,u.data,(u.ord+1)*sizeof(ieee));
  //ta postopek se zanasa na to, da je v->data[v->ord]=+-1? Ali slucajno ne deli z vodilnim clenom?
  int kord=u.ord-v.ord-1;
  if (v.last() < 0){//vodilni clen hocemo pozitiven - ocitno obrnemo predznak x
    for (int k = kord; k >= 0; k -= 2){
      r[k] = -r[k];
    }
    for (int k = kord+1; k >= 0; k--){//kord+1=red kvocienta
      for (int j = v.ord  - 1; j >= 0; j--){
	r[k+j]=-r[k+j]-r[v.ord + k] * v[j];
      }
    }
  }else{
    for (int k = kord+1; k >= 0; k--){
      for (int j = v.ord - 1; j >= 0; j--){
	r[k+j] -= r[v.ord + k] * v[j];
      }
    }
  }

  int k = v.ord - 1;//order!


  while (k >= 0 && fabs(r[k]) < SMALL_ENOUGH){//kill leading zeroes
    r[k] = 0;
    k--;
  }

  r.ord = (k < 0) ? 0 : k;

  return r.ord;
}


static void sturm_buildsturm(sturm& strm){
  int ord=strm[0].ord;
  //calculate the derivative
  {
    strm[1].ord=ord-1;
    ieee iff=((ieee)1)/ord;
    for(int i=1;i<=ord;++i){
      strm[1][i-1]=iff*i*strm[0][i];
    }
  }
  if(ord<2){
    strm.n=1;
    return;
  }
  //the rest of the Sturm sequence
  int index;
  for(index=2;index<=ord;index++){
    if(!sturm_modp(strm[index-2],strm[index-1],strm[index]))break;//terminates when remainder=const
    // reverse the sign and normalize
    ieee invf = -1/fabs(strm[index].last());
    for(int i=strm[index].ord;i>=0;i--){
      strm[index][i]*=invf;
    }
  }
  //reverse the last sign
  strm[index][0] = -strm[index][0];

  strm.n=index;//sequence length

#if DEBUG>1
  fprintf(stderr,"sturm\n");
  fprintf(stderr,"n=%d\n",strm.n);
  for(int i=0;i<=strm.n;i++){
    fprintf(stderr,"[%d] ",strm[i].ord);
    for(int j=0;j<=strm[i].ord;j++){
      fprintf(stderr,"%g ",strm[i][j]);
    }
    fprintf(stderr,"\n");
  }
#endif
}

static int sturm_numchanges(sturm strm, ieee x){
  int changes=0;
  ieee lf = strm[0](x);

  for(int i=1;i<=strm.n;i++){
    ieee f = strm[i](x);
    if (lf == 0.0 || lf * f < 0){
      changes++;
    }
    lf = f;
  }

  return changes;
}

static int sturm_bracket_newton(sturm strm, ieee a, ieee b, ieee* root){
  //cache the polynomials
  poly& poli=strm[0];
  poly& deriv=strm[1];

  ieee fa=poli(a);
  ieee fb=poli(b);
  if (fa * fb > 0.0){
    return 0;
  }
  //tukaj mogoce pride tudi testiranje po y smeri?

  // which part of the interval is used in the Newton's method
  int do_right=0;

  ieee x,fx;

  int order=poli.ord;

  // initial bisection: initial interval is wide, might not converge
  // with Newton at first, better perform one bisection step before diving in
  x=HALF*(a+b);
  fx=poli(x);
  if(fx*fb>0){// new right boundary
    fb=fx;
    b=x;
  }else{// new left boundary
    fa=fx;
    a=x;
  }
  x=HALF*(a+b);
  fx=poli(x);
  if(fx*fb>0){// new right boundary
    fb=fx;
    b=x;
  }else{// new left boundary
    fa=fx;
    a=x;
  }

  for (int its = 0; its < MAX_ITER; its++){
    int do_bisect=1;
    if(do_right){ // newton on the right boundary
      ieee dfb=order*deriv(b); // calculate the derivative
      if(dfb*fb>0){// check direction, also avoid division by zero
	ieee shft=fb/dfb;
	x=b-shft;
	if(shft<RELERROR){// converged on the x axis
	  *root=x;
	  return fabs(dfb)>DOUBLEROOT_EPS?1:2;
	}
	if(x>a){// don't step over bounds
	  fx=poli(x);// calculate next boundary value
	  if(fx*fb>0){// new right boundary
	    fb=fx;
	    b=x;
	  }else{// new left boundary
	    fa=fx;
	    a=x;
	    do_right=0; // switch sides
	  }
	  do_bisect=0; // no need for bisection, newton works
	}
      }
    } else { // newton on the left boundary
      ieee dfa=order*deriv(a);
      if(dfa*fa<0){// check direction
	ieee shft=fa/dfa;
	x=a-shft;
	if(-shft<RELERROR){
	  *root=x;
	  return fabs(dfa)>DOUBLEROOT_EPS?1:2;
	}
	if(x<b){
	  fx=poli(x);
	  if(fx*fb>0){
	    fb=fx;
	    b=x;
	    do_right=1;
	  }else{
	    fa=fx;
	    a=x;
	  }
	  do_bisect=0;
	}
      }
    }

    if(do_bisect){// newton jumped out of bounds, do some bisection
      x=HALF*(a+b);
      fx=poli(x);
      if(fx*fb>0){
	fb=fx;
	b=x;
	do_right=1; // select the midpoint as new Newton value
      }else{
	fa=fx;
	a=x;
	do_right=0; // select the midpoint as new Newton value
      }
    }


    ieee absx=fabs(x);
    if(absx<1)absx=1;
    if (b-a < RELERROR*absx){
	*root = x;
	return fabs(deriv(x))>DOUBLEROOT_EPS?1:2;
    }
    if (fabs(fx) < RELERROR){
      *root = x;
      return fabs(deriv(x))>DOUBLEROOT_EPS?1:2;
    }

  }
  fprintf(stderr,"sturm solver: Newton iteration failed to converge in %d steps, interval width (%g), boundary values (%g,%g), using midpoint %g\n",MAX_ITER,b-a,fa,fb,HALF*(b-a));
  *root=HALF*(b-a);
  return 1;
}

static int sturm_bisection(poly& poli, ieee a, ieee b, ieee* root){
  ieee fa=poli(a);
  ieee fb=poli(b);
  if (fa * fb > 0.0){
    return 0;
  }

  ieee x,fx;
  for (int its = 0; its < MAX_ITER; its++){
    x=HALF*(a+b);
    fx=poli(x);
    if(fx==0){
      int its2=0;
      ieee xx,fxx;
      xx=HALF*(a+x);
      fxx=poli(xx);
      while(fa*fxx>0 && a!=xx && its2<MAX_ITER){
	a=xx;
	fa=fxx;
	xx=HALF*(a+x);
	fxx=poli(xx);
	++its2;
      }
      xx=HALF*(b+x);
      fxx=poli(xx);
      its2=0;
      while(fb*fxx>0 && b!=xx && its2<MAX_ITER){
	b=xx;
	fb=fxx;
	xx=HALF*(b+x);
	fxx=poli(xx);
	++its2;
      }
      x=HALF*(a+b);
      *root=x;
      return 1;
    }
    if(fx*fb>0){
      fb=fx;
      b=x;
    }else{
      fa=fx;
      a=x;
    }

    ieee absx=fabs(x);
    if(absx<1)absx=1;
    if (b-a < BISECTION_FINESSE*absx){
      *root=x;
      return 1;
    }

  }
  fprintf(stderr,"sturm solver: multiple root bisection exceeded number of iterations\n");
  *root=x;
  return 1;
}

static int sturm_deflate(sturm& strm, ieee x){
  ieee lead=strm[0].last();
  strm[0].ord--;
  for(int n=strm[0].ord;n>=0;--n){
    ieee newlead=strm[0][n]+lead*x;
    strm[0][n]=lead;
    lead=newlead;
  }
  return fabs(lead)<DOUBLEROOT_EPS;
}

static int sturm_bisect(sturm strm, ieee min_value, ieee max_value, int atmin, int  atmax, array& out);

static int sturm_multiple_roots(sturm strm, ieee min_value, ieee max_value, array& out){
  fprintf(stderr,"sturm solver: possible multiple root detected on [%g,%g], accuracy is questionable\n",min_value,max_value);
  int doubleroot=0;
  ieee root;
  ieee fa=strm[0](min_value);
  ieee fb=strm[0](max_value);
  sturm strm2;
  strm2.allocate(strm[0].ord);
  if(fa*fb>0){//even
    doubleroot=1;
    //find the root of the derivative
    memcpy(strm2[0].data,strm[1].data,(strm[1].ord+1)*sizeof(ieee));
    strm2[0].ord=strm[1].ord;
    sturm_buildsturm(strm2);
    int atmn2=sturm_numchanges(strm2,min_value);
    int atmx2=sturm_numchanges(strm2,max_value);
    array tmp;
    int rts=sturm_bisect(strm2,min_value,max_value,atmn2,atmx2,tmp);
    if(!rts){
      fprintf(stderr,"sturm solver: multiple root but derivative has no roots\n");
      strm2.deallocate();
      return 0;
    }
    if(rts){
      array::iterator it=tmp.begin();
      ieee minimum=fabs(strm[0]((*it).d));
      array::iterator blah=it;
      //find the correct root
      for(++it;it.ready();++it){
	ieee val=fabs(strm[0]((*it).d));
	if(val<minimum){
	  minimum=val;
	  blah=it;
	}
      }
      if(minimum>DOUBLEROOT_EPS){
	fprintf(stderr,"sturm solver: multiple root but derivative has no roots\n");
	strm2.deallocate();
	return 0;
      }
      root=(*blah).d;
      array::iterator il=blah;
      --il;
      if(il.ready()){
	min_value=HALF*(root+((*il).d));
      }
      array::iterator ir=blah;
      ++ir;
      if(ir.ready()){
	max_value=HALF*(root+((*ir).d));
      }
      if(sturm_bisection(strm2[0],min_value,max_value,&root)==0){
	fprintf(stderr,"sturm solver: multiple root but derivative has no roots\n");
	strm2.deallocate();
	return 0;
      }

    }
  }else{//odd
    if(sturm_bisection(strm[0],min_value,max_value,&root)==0){
      fprintf(stderr,"sturm solver: multiple roots, bisection failed\n");
      strm2.deallocate();
      return 0;
    }
  }
  strm2[0].ord=strm[0].ord;
  memcpy(strm2[0].data,strm[0].data,(strm[0].ord+1)*sizeof(ieee));
  int count=0;
  for(int i=0;i<1+0*doubleroot;i++){
    count++;
    out.push_back(value(root));
    sturm_deflate(strm2,root);
  }
  sturm_buildsturm(strm2);

  if(sturm_numchanges(strm2,min_value)>sturm_numchanges(strm2,max_value)){
    count+=sturm_multiple_roots(strm2, min_value, max_value, out);
  }
  strm2.deallocate();
  return count;
}

static int sturm_bisect(sturm strm, ieee min_value, ieee max_value, int atmin, int  atmax, array& out){
  if (atmin - atmax == 1){//single root bracket, perform iteration
    ieee root;
    if(sturm_bracket_newton(strm,min_value,max_value,&root)==1){
      #if DEBUG>0
      fprintf(stderr,"sturm solver: newton final bracket [%g,%g,%g]\n",min_value,root,max_value);
      #endif
      out.push_back(value(root));
      return 1;
    }else{
      #if DEBUG>0
      fprintf(stderr,"sturm solver: problematic root at [%g,%g]\n",min_value,max_value);
      #endif
      return sturm_multiple_roots(strm,min_value,max_value,out);
    }
  }
  // There is more than one root in the interval.  Bisect to find new intervals.
  for (int its = 0; its < MAX_ITER; its++){
    ieee mid = (min_value + max_value)*HALF;
    int atmid = sturm_numchanges(strm, mid);//sturm at the middle

    if ((atmid<atmax) || (atmid>atmin)){//unlikely?
      mid=min_value*(ieee)(0.5*(sqrt(5)-1)) + max_value*(ieee)(0.5*(3-sqrt(5)));
      atmid = sturm_numchanges(strm, mid);
      if((atmid<atmax) || (atmid>atmin)){
	fprintf(stderr,"sturm solver: impossible sturm counts on bracket [%g,%g]: (%d:%d:%d)\n",min_value,max_value,atmin,atmid,atmax);
	return 0;
      }
    }
    int n1 = atmin - atmid;
    int n2 = atmid - atmax;
    if ((n1 != 0) && (n2 != 0)){
      n1 = sturm_bisect(strm, min_value, mid, atmin, atmid, out);
      n2 = sturm_bisect(strm, mid, max_value, atmid, atmax, out);
      return n1 + n2;
    }
    if (n1 == 0){
      min_value = mid;
    }else{
      max_value = mid;
    }
  }
  // Took too long to bisect.  Just return what we got.
  fprintf(stderr,"sturm solver: iteration limit exceeded in sturm bisection, returning the midpoint: 1 root instead of %d\n",atmin-atmax);
  out.push_back(value(HALF*(min_value + max_value)));
  return 1;
}

int polysolve(array& polynomial, array& out){
  int n2=polynomial.size()-1;
  int n1=0;
  //trim zeroes
  for(int i=n2;i>=0;i--){
    if(polynomial[i].d==0){
      n2=i-1;
    }else break;
  }
  //front zeroes
  for(int i=0;i<=n2;i++){
    if(polynomial[i].d==0){
      out.push_back(value((ieee)0));
      n1=i+1;
    }else{
      break;
    }
  }
  switch(n2-n1){//n2-n1 is order of the trimmed polynomial
    case -1: return 0; //shouldn't happen
    case 0: return 0;
    case 1:{
      out.push_back(value(-polynomial[n1].d/polynomial[n1+1].d));
      return 0;
    }
    case 2:{
      ieee inv=1/polynomial[n1+2].d;
      ieee u=polynomial[n1+1].d*inv;
      ieee v=polynomial[n1].d*inv;
      ieee disc=u*u-4*v;
      if(disc<-((ieee)1e-14)*u*u)return 0;
      if(disc<0)disc=0;
      out.push_back(value(HALF*(-u+sqrt(disc))));
      out.push_back(value(HALF*(-u-sqrt(disc))));
      return 0;
    }

  }
  //now start the sturm method!

  int order=n2-n1;

  //poly* strm=(poly*)malloc((order+1)*sizeof(poly));
  sturm strm;
  strm.allocate(order);
  //fprintf(stderr,"%p:\n",strm.data);
  //for(int i=0;i<=order;i++){
    //fprintf(stderr,"%d: %p\n",i,strm.data[i]);
  //}

  //put the normalized polynomial in the first sturm line
  ieee inv=1/polynomial[n2].d;
  for (int i = 0; i < order; i++){
    strm[0][i] = polynomial[i+n1].d*inv;
  }
  strm[0][order]=1;
  strm[0].ord=order;

  // Build the Sturm sequence
  int atmin, atmax, atmid;

  sturm_buildsturm(strm);

  if(!sturm_visible_roots(strm,atmin,atmid,atmax)){
    strm.deallocate();
    return 0;
  }

  ieee min_value, max_value;

  //Lagrange bounds
  ieee maxquot=0;
  ieee secondquot=0;
  for(int i=0;i<order;i++){
    ieee cof=strm[0][i];
    ieee val;
    switch(order-i){
      case 1:
	val=fabs(cof);
	break;
      case 2:
	val=sqrt(fabs(cof));
	break;
      default:
	val=pow(fabs(cof),1.0/(order-i));
	break;
    }
    if(val>maxquot){secondquot=maxquot;maxquot=val;}
    else if(val>secondquot){secondquot=val;}

    max_value=maxquot+secondquot+SMALL_ENOUGH;
    min_value=-max_value;
#if DEBUG>0
    fprintf(stderr,"sturm solver: Lagrange bound [%g:%g]\n",min_value,max_value);
#endif
  }

  //rootfinding operation

  int nroots=0;
  if(atmin-atmid)nroots+=sturm_bisect(strm, min_value, 0, atmin, atmid, out);
  if(atmid-atmax)nroots+=sturm_bisect(strm, 0, max_value, atmid, atmax, out);

  strm.deallocate();

  return 0;
}
#endif

//BAIRSTOW

#ifdef BAIRSTOW

static void bairstow_getp(poly& p, ieee u, ieee v, ieee& c, ieee& d, ieee& g, ieee& h){
  int n=p.size-1;
  ieee b1=0;
  ieee b2=0;
  ieee f1=0;
  ieee f2=0;
  for(int i=n-2;i>=0;i--){
    ieee tmpb=p[i+2]-u*b1-v*b2;
    ieee tmpf=b2-u*f1-v*f2;
    b2=b1;
    b1=tmpb;
    f2=f1;
    f1=tmpf;
  }
  c=p[1]-u*b1-v*b2;
  d=p[0]-v*b1;
  g=b2-u*f1-v*f2;
  h=b1-v*f1;
}

static int bairstow_iter(poly& p, ieee& u, ieee& v, ieee& error,int limit){
  //newton iteration
  ieee c,d,g,h;
  ieee det;
  ieee err2;

  int count=0;
  while(count<limit){
    bairstow_getp(p,u,v,c,d,g,h);
    det=v*g*g+h*h-h*u*g;
    if(fabs(det)<1e-16){
      if((fabs(c)<1e-15)&&(fabs(d)<1e-15))break;//we hit the roots
      u+=AA/10;
      v+=PI/10;
      #if DEBUG>0
      fprintf(stderr,"bairstow solver: zero determinant occurred, retrying with u=%g, v=%g\n",(double)u,(double)v);
      #endif
      count++;
      continue;
    }
    det=1/det;
    ieee du=det*(-h*c+g*d);
    ieee dv=det*(-g*v*c+(g*u-h)*d);
    u-=du;
    v-=dv;
    error=sqrt(du*du+dv*dv);
    err2=sqrt(c*c+d*d);
    #if DEBUG>0
    fprintf(stderr,"bairstow solver: iteration step %d; error=%g, error(cd)=%g\n",count,(double)error,(double)err2);
    #endif
    if((error<1e-15)&&(err2<1e-9))break;
    count++;
  }
  if(err2>1e-9)error=1.;
  return count;
}

//"p" and "lower" must be allocated to accept polynomial extended to the next even order
static int bairstow_step(poly& p, poly& lower, array& out, int& addedzero){
  int n=p.size-1;
  #if DEBUG>0
  fprintf(stderr,"bairstow solver: starting step; n=%d\n",n);
  #endif
  //initial approximation
  ieee u=0;
  ieee v=-pow(fabs(p[0]/p[n]),2./n);

  #if DEBUG>0
  fprintf(stderr,"bairstow solver: initial approximation; u=%g, v=%g\n",(double)u,(double)v);
  #endif
  ieee error;
  int limit=n*24;
  int count=bairstow_iter(p, u, v, error,limit);

  if((count==limit)&&(error>1e-9)){
    u=p[n-1]/p[n];
    v=p[n-2]/p[n];
    #if DEBUG>0
    fprintf(stderr,"bairstow solver: failed once, trying different approach; u=%g, v=%g\n",(double)u,(double)v);
    #endif
    count=bairstow_iter(p, u, v, error,limit);
  }

  if((count==limit)&&(error>1e-9)&&(n%2==1)){
    #if DEBUG>0
    fprintf(stderr,"bairstow solver: failed twice, making polynomial of even order\n");
    #endif
    if(out.size()>0){
      ieee val=out.back().d;
      out.pop_back();
      //multiply poly by {-val 1}
      p[n+1]=p[n];
      p.size++;
      for(int i=n;i>0;i--){
	p[i]=p[i-1]-p[i]*val;
      }
      p[0]*=-val;
    }else{
      p[n+1]=p[n];
      p.size++;
      for(int i=n;i>0;i--){
	p[i]=p[i-1];
      }
      p[0]=0;
      addedzero=1;
#if DEBUG>0
      fprintf(stderr,"bairstow solver: added artificial zero\n");
#endif
    }
    n++;
    u=0;
    v=-pow(fabs(p[0]/p[n]),2./n);
    #if DEBUG>0
    fprintf(stderr,"bairstow solver: new approximation; u=%g, v=%g\n",(double)u,(double)v);
    #endif
    count=bairstow_iter(p, u, v, error,limit);
  }

  if(count==limit){
    if(error<1e-13){
    }else
    if(error<1e-11){
      fprintf(stderr,"bairstow solver: low accuracy (%g), possibly multiple root\n",(double)error);
    }else if(error<1e-7){
      fprintf(stderr,"bairstow solver: seriously low accuracy (%g), possibly multiple root\n",(double)error);
    }else{
      fprintf(stderr,"bairstow solver: failed to converge in %d steps\n",limit);
      return 1;
    }
  }
  //divide to obtain lower-order polynomial
  lower.size=n-1;
  ieee b1=0;
  ieee b2=0;
  for(int i=n-2;i>=0;i--){
    ieee tmpb=p[i+2]-u*b1-v*b2;
    lower[i]=tmpb;
    b2=b1;
    b1=tmpb;
  }
    #if DEBUG>0
    fprintf(stderr,"bairstow solver: successfully divided\n");
    #endif
  //found roots
  ieee disc=u*u-4*v;
  if(disc<-1e-14*u*u)return 0;
  if(disc<0)disc=0;
  out.push_back(value(((ieee)0.5)*(-u+sqrt(disc))));
  out.push_back(value(((ieee)0.5)*(-u-sqrt(disc))));
  return 0;
}

int polysolve(array& polynomial, array& out){
  int n2=polynomial.size();
  int n1=0;
  //trim zeroes
  for(int i=n2-1;i>=0;i--){
    if(polynomial[i].d==0){
      n2=i;
    }else break;
  }
  //front zeroes
  for(int i=0;i<n2;i++){
    if(polynomial[i].d==0){
      out.push_back(value((ieee)0));
      n1=i+1;
    }else{
      break;
    }
  }
  if(n2-n1>12){
    fprintf(stderr,"bairstow solver: warning, polynomial order is high (%d)\n",n2-n1-1);
  }
  switch(n2-n1){
    case 0:return 0;//all reals are solutions
    case 1:{//no zeroes
      return 0;
    }
    case 2:{
      out.push_back(value(-polynomial[n1].d/polynomial[n1+1].d));
      return 0;
    }
    case 3:{
      ieee u=polynomial[n1+1].d/polynomial[n1+2].d;
      ieee v=polynomial[n1].d/polynomial[n1+2].d;
      ieee disc=u*u-4*v;
      if(disc<-1e-14*u*u)return 0;
      if(disc<0)disc=0;
      out.push_back(value(((ieee)0.5)*(-u+sqrt(disc))));
      out.push_back(value(((ieee)0.5)*(-u-sqrt(disc))));
      return 0;
    }
    default:{
      int addedzero=0;
      poly p;
      p.alloc(n2-n1+1);
      for(int i=n1;i<n2;i++){
	p[i-n1]=polynomial[i].d/polynomial[n2-1].d;
      }
      p.size=n2-n1;
      poly p2;
      p2.alloc(n2-n1+1);
      while(p.size>3){
	if(bairstow_step(p,p2,out,addedzero)){
	  if(addedzero)out.clear();
	  p.dealloc();
	  p2.dealloc();
	  return 1;
	}else{
	  poly p3=p;
	  p=p2;
	  p2=p3;
	}
      }
      //now we got polynomial of order 1 or 2:
      if(p.size==2){
	out.push_back(value(-p[0]/p[1]));
      }else{
	ieee u=p[1]/p[2];
	ieee v=p[0]/p[2];
	ieee disc=u*u-4*v;
	if(disc>-((ieee)1e-14)*u*u){
	  if(disc<0)disc=0;
	  out.push_back(value(((ieee)0.5)*(-u+sqrt(disc))));
	  out.push_back(value(((ieee)0.5)*(-u-sqrt(disc))));
	}
      }
      p.dealloc();
      p2.dealloc();
      if(addedzero){
#if DEBUG>0
	fprintf(stderr,"bairstow solver: cleaning up added zero\n");
#endif
	int minindex=-1;
	ieee minz=1e-3;
	for(int j=0;j<out.size();j++){
	  ieee fbs=fabs(out[j].d);
	  if(fbs<minz){
	    minindex=j;
	    minz=fbs;
	  }
	}
	if(minindex>-1){
	  out.erase(minindex);
	}
	else{
	  fprintf(stderr,"bairstow solver: warning, added zero disappeared, one root may be wrong or missing\n");
	}
      }
      return 0;
    }
  }
}
#endif //BAIRSTOW

void trimzeroes(array& a){
  while(a.size()&&(a.back().d==0)){
    a.pop_back();
  }
}

int polydivmod(array& a, array& b, array& divmod){
  int na=a.size();
  int nb=b.size();
  int n=na-nb+1;
  divmod.transfer(a);
  if(na<nb){//not divisible, everything is remainder
    return na;
  }
  for(int i=n-1;i>=0;i--){
    if(divmod[i+nb-1].d==0)continue;
    divmod[i+nb-1]=divmod[i+nb-1]/b[nb-1].d;
    for(int j=0;j<nb-1;j++){
      divmod[i+j]=divmod[i+j]-b[j]*divmod[i+nb-1].d;
    }
  }
  return na-n;
}

void roots_to_poly(array& roots, array& out){
  int n=roots.size();
  if(n==0){
    out.push_back(value((ieee)1));
    return;
  }
  if(n==1){
    out.push_back(value((ieee)(-roots[0].d)));
    out.push_back(value((ieee)1));
    return;
  }
  int len=1;
  out.push_back(value((ieee)1));
  for(array::iterator it=roots.begin();it.ready();++it){
    value vx=-*it;
    out.push_back(out.back());
    for(int i=len-1;i>0;--i){
      out[i]=out[i]*vx+out[i-1];
    }
    out[0]*=vx;
    len++;
  }
}

//code from wikipedia
//takes already positive values
static itype gcd_pair(itype u, itype v){
  int shift;
  /* GCD(0,v) == v; GCD(u,0) == u, GCD(0,0) == 0 */
  if (!u)return v;
  if (!v)return u;
 
  /* Let shift := lg K, where K is the greatest power of 2
        dividing both u and v. */
  for (shift = 0; ((u | v) & 1) == 0; ++shift) {
    u >>= 1;
    v >>= 1;
  }
 
  while ((u & 1) == 0)u >>= 1;
 
  // From here on, u is always odd.
  do{
    // remove all factors of 2 in v -- they are not common
    //   note: v is not zero, so while will terminate
    while((v & 1) == 0)v >>= 1;
    if (u > v) {
      itype t = v; v = u; u = t;
    }  // Swap u and v.
    v-=u;
  } while (v);
  // restore common factors of 2
  return u << shift;
}

//one could precompute common shift
void gcd(array& a, array& out){
  if(!a.size())return;
  int presign=1;
  //test if all the operands are integers and factor out the signs (even number of minuses yields positive result)
  for(array::iterator it=a.begin();it.ready();++it){
    if((*it).type!=INTEGER){
      fprintf(stderr,"gcd: warning, noninteger value encountered, returning empty array\n");
      return;
    }
    if((*it).i<0){
      presign=-presign;
      (*it).i=-(*it).i;
      (*it).d=-(*it).d;//not needed but here for consistency
    }
  }
  if(a.size()==1){
    out.push_back(a[0]);
    return;
  }
  //perform the algorithm
  itype result=a[0].i;
  for(array::iterator it=a.get(1);it.ready();++it){
    result=gcd_pair(result,(*it).i);
  }
  out.push_back(presign*result);
}

void lcm(array& a, array& out){
  int nonzero=1;
  if(!a.size())return;
  //test if all the operands are integers and factor out the signs (even number of minuses yields positive result)
  for(array::iterator it=a.begin();it.ready();++it){
    if((*it).type!=INTEGER){
      fprintf(stderr,"lcm: warning, noninteger value encountered, returning empty array\n");
      return;
    }
    if((*it).i<0){
      (*it).i=-(*it).i;
      (*it).d=-(*it).d;//not needed but here for consistency
    }
    if((*it).i==0)nonzero=0;
  }
  if(a.size()==1){
    out.push_back(a[0]);
    return;
  }
  if(!nonzero){
    out.push_back(VAL_ZERO);
    return;
  }
  //perform the algorithm
  itype result=a[0].i;
  for(array::iterator it=a.get(1);it.ready();++it){
    itype b=(*it).i;
    itype g=gcd_pair(result,b);
#ifdef TRAP_OVR
    char flag=0;
    imul_(result,b/g,flag);
    if(flag){
      fprintf(stderr,"runtime: integer overflow on multiplication in lcm{...}, returning empty array\n");
      return;
    }
#else
    result*=(b/g);
#endif
  }
  out.push_back(result);
}


void pfactor(itype p, array& out){
  static const uint jumptable[]={6,4,2,4,2,4,6,2};
  if(p==0){
    out.push_back(VAL_ZERO);
    return;
  }else if(p<0){
    out.push_back(VAL_NEG);
    p=-p;
  }
  if(p==1)return;//not valid prime
  while(!(p&1)){//remove twos
    p>>=1;
    out.push_back((itype)2);
  }
  while(!(p%3)){//threes
    p/=3;
    out.push_back((itype)3);
  }
  while(!(p%5)){//fives
    p/=5;
    out.push_back((itype)5);
  }
  if(value(p).is_prime()){//if it is prime, don't bother
    out.push_back(p);
    return;
  }
  uint index=1;
  for(uint64_t i=7;i*i<=p;i+=jumptable[0x7&(index++)]){
    int flag=0;

    while(!(p%i)){
      p/=i;
      out.push_back((itype)i);
      flag=1;
    }

    if(flag && value(p).is_prime())break;
#ifdef SIGHANDLE
    if(shared::interrupt){break;}
#endif
  }
  if(p>1){
    out.push_back(p);
  }
}

itype onephi(itype n){
  static const uint jumptable[]={6,4,2,4,2,4,6,2};
  if(n<3)return 1;
  uint result=1;
  uint more_than_once=0;
  while(!(n&1)){//remove twos
    n>>=1;
    if(more_than_once){
      result*=2;
    }else{
      more_than_once=1;
    }
  }
  more_than_once=0;
  while(!(n%3)){//threes
    n/=3;
    if(more_than_once){
      result*=3;
    }else{
      result*=2;
      more_than_once=1;
    }
  }
  more_than_once=0;
  while(!(n%5)){//fives
    n/=5;
    if(more_than_once){
      result*=5;
    }else{
      result*=4;
      more_than_once=1;
    }
  }
  if(value(n).is_prime()){//if it is prime, don't bother
    result*=n-1;
    return result;
  }
  uint index=1;
  for(uint i=7;i*i<n;i+=jumptable[0x7&(index++)]){
    int flag=0;
    more_than_once=0;
    while(!(n%i)){
    flag=1;
      n/=i;
      if(more_than_once){
	result*=i;
      }else{
	result*=i-1;
	more_than_once=1;
      }
    }
    if(flag && value(n).is_prime())break;
#ifdef SIGHANDLE
    if(shared::interrupt){break;}
#endif
  }
  if(n>1){
    result*=n-1;
  }
  return result;
}
