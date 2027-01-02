///////////////////////////////////////////////////////////////////////////////
//                                                         
// DecTest.cc
// -------------
// Decimal class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2026 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////


#include "../src/Exception.h"
#include "../src/Decimal.h"

int main(int argc, char **argv)
{
    int numCheck = 30;
    int checkCount = 1;
    
    try {
       

       	
	//Decimal d1("-1.27");

	// Decimal d1("0");
	
	// Decimal d1("0000.0");
	//Decimal d1("00004.45");	
	

	// cout << "D=" << d1.toChain() << endl;
	
	
	// cout << "Scale to 2 with half up " << d1.scaleTo(2, Decimal::HALFUP) << endl;

	/*
	Decimal t1("0.11");
	Decimal t2("4.89");
	
	Decimal t3 = t2.mul(t1);
	
	cout << t3.toChain() << endl;
	if ( t3.toChain() == Chain("0.5379") )
	    cout << "ok " << checkCount << " - mul with no rounding" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with no rounding" << endl;
	checkCount++;
	
	if (  t3.scaleTo(2).toChain() == Chain("0.53") )
	    cout << "ok " << checkCount << " - mul with default rounding" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with default rounding" << endl;
	checkCount++;
	*/

	/*
	Decimal dxx1("119.00");
	Decimal dxx2("100.00");
	
	Decimal dxx3 = dxx1.div(dxx2);	
		
	if (  dxx3.toChain() == Chain("1.19") )
	    cout << "ok " << checkCount << " - div <" << endl;
	else
	    cout << "not ok " << checkCount << " - div < " << endl;
	checkCount++;
	
	
	Decimal xx1("3.451");
	Decimal xx2("4");
	
	Decimal dcheck = xx1.sub(xx2);
	    
	    
	cout << dcheck.toChain() << endl;
	if (  dcheck.toChain() == Chain("-0.549") )
	    cout << "ok " << checkCount << " - sub" << endl;
	else
	    cout << "not ok " << checkCount << " - sub" << endl;
	checkCount++;
	*/
	
	//////////////


	
	cout << "1.." << numCheck << endl;

	// 1
	Decimal d01(".97");
	if ( d01.toChain() == Chain("0.97") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;


	// 2
	Decimal dx("23.4800");
	// cout << dx.toChain() << endl;
	if ( dx.toChain() == Chain("23.4800") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;


	//3
	Decimal d021("0");
	// cout << d021.toChain() << endl;
	if ( d021.toChain() == Chain("0.0") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;

	// 4
	Decimal d022("0.0");
	// cout << d022.toChain() << endl;
	if ( d022.toChain() == Chain("0.0") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;

	// 5
	Decimal d023("0.000");
	// cout << d023.toChain() << endl;
	if ( d023.toChain() == Chain("0.000") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;
	
	// 6
	Decimal d024("0000.0");
	// cout << d024.toChain() << endl;
	if ( d024.toChain() == Chain("0.0") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;
	
	// 7
	Decimal d03("00004.45");	
	if ( d03.toChain() == Chain("4.45") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;

	// 8
	Decimal d04("00004.450000");
	// cout << d04.toChain() << endl;
	if ( d04.toChain() == Chain("4.450000") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;


	// 9
	Decimal d05("00000.06780000");
	
	if ( d05.toChain() == Chain("0.06780000") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;

	// 10
	Decimal d06("119.00");	
	if ( d06.toChain() == Chain("119.00") )
	    cout << "ok " << checkCount << " - constructor" << endl;
	else
	    cout << "not ok " << checkCount << " - constructor" << endl;
	checkCount++;


	
	// 11
	Decimal d1("179.97");
	Decimal d2("120.11");
	Decimal d3("13.0");
	Decimal d4("4.987");      
	Decimal d5("16.987");
	
	if ( d2 < d1 )
	    cout << "ok " << checkCount << " - operator <" << endl;
	else
	    cout << "not ok " << checkCount << " - operator <" << endl;
	checkCount++;


	// 12
	if ( d4 < d3 )
	    cout << "ok " << checkCount << " - operator <" << endl;
	else
	    cout << "not ok " << checkCount << " - operator <" << endl;
	checkCount++;


	// 13
	if ( d3 < d2 )
	    cout << "ok " << checkCount << " - operator <" << endl;
	else
	    cout << "not ok " << checkCount << " - operator <" << endl;
	checkCount++;

	// 14
	if ( d3 < d5 )
	    cout << "ok " << checkCount << " - operator <" << endl;
	else
	    cout << "not ok " << checkCount << " - operator <" << endl;
	checkCount++;

	// 15
	Decimal dadd = d3.add(d4);
	if (  dadd.toChain() == Chain("17.987") )
	    cout << "ok " << checkCount << " - add" << endl;
	else
	    cout << "not ok " << checkCount << " - add" << endl;
	checkCount++;

	// 16
	Decimal f1("5.0000");
	Decimal f2("0.0");
	Decimal ddiv = f2.div(f1);

	// cout <<  "XXXXXXXX" << ddiv.toChain() << endl;
	
	if (  ddiv.toChain() == Chain("0.0") )
	    cout << "ok " << checkCount << " - div 1" << endl;
	else
	    cout << "not ok " << checkCount << " - div 1" << endl;
	checkCount++;


	// eval term div (fixed)
	// eval facor div (fixed)-26.061528

	// 17
	Decimal f1n("-26.362528");
	Decimal f2n("-2606.152800");
	Decimal ddivn = f2n.div(f1n);

	// cout << ddivn << endl;
	
	if (  ddivn.toChain() == Chain("98.858227") )
	    cout << "ok " << checkCount << " - div 2" << endl;
	else
	    cout << "not ok " << checkCount << " - div 2" << endl;
	checkCount++;


	// 18
	Decimal dsub = d1.sub(d2);

	// cout << "DSUB = " << dsub.toChain() << endl;
	
	if (  dsub.toChain() == Chain("59.86") )
	    cout << "ok " << checkCount << " - sub" << endl;
	else
	    cout << "not ok " << checkCount << " - sub" << endl;
	checkCount++;
	

	// 19
	Decimal c1("12.4");
	Decimal c2("12.44234");
	
	if (  c1 < c2 )
	    cout << "ok " << checkCount << " - op <" << endl;
	else
	    cout << "not ok " << checkCount << " - op < " << endl;
	checkCount++;

	// 20
	Decimal dxx1("119.00");
	Decimal dxx2("100.00");

	Decimal dxx3 = dxx1.div(dxx2);	



	// cout << dxx3.toChain() << endl;
	
	if (  dxx3.toChain() == Chain("1.19") )
	    cout << "ok " << checkCount << " - div <" << endl;
	else
	    cout << "not ok " << checkCount << " - div < " << endl;
	checkCount++;


	// 21
	Decimal dcomp1("0.001");
	Decimal dcomp2("0.001000");

	Decimal dzero1("-0.000");
	Decimal dzero2("0.000000");
	
	if (  dcomp1 == dcomp2 && dzero1 == dzero2 )
	    cout << "ok " << checkCount << " - comp check" << endl;
	else
	    cout << "not ok " << checkCount << " - comp check " << endl;
	checkCount++;	

	
	// 22
	Decimal scaleSource("1.34667");
	Decimal scaleTarget = scaleSource.scaleTo(2, Decimal::UP);


	if (  scaleTarget.toChain() == Chain("1.35") )
	    cout << "ok " << checkCount << " - scale check" << endl;
	else
	    cout << "not ok " << checkCount << " - scale check " << endl;
	checkCount++;	

	// 23
	Decimal t1("0.11");
	Decimal t2("4.89");
	Decimal t3 = t2.mul(t1);
	       
	if ( t3.toChain() == Chain("0.5379") )
	    cout << "ok " << checkCount << " - mul with no rounding" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with no rounding" << endl;
	checkCount++;


	// 24
	if (  t3.scaleTo(2).toChain() == Chain("0.53") )
	    cout << "ok " << checkCount << " - mul with default rounding" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with default rounding" << endl;
	checkCount++;


	// 25
	Decimal x1("0.11");
	Decimal x2("4.87");
	
	Decimal x3 = x2.mul(x1);
	
	
	if (  x3.scaleTo(2, Decimal::HALFUP).toChain() == Chain("0.54") )
	    cout << "ok " << checkCount << " - mul with half up rounding up" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with half up rounding up" << endl;
	checkCount++;

	
	// 26

	Decimal xx1("0.11");
	Decimal xx2("4.86");
	
	Decimal xx3 = xx2.mul(xx1);
	
	    
	if (  xx3.scaleTo(2, Decimal::HALFUP).toChain() == Chain("0.53") )
	    cout << "ok " << checkCount << " - mul with half up rounding down" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with half up rounding down" << endl;
	checkCount++;

	// 27

	Decimal y1("1.112");
	Decimal y2("1.87");
	
	Decimal y3 = y1.mul(y2);

	if ( y1.mul(y2).scaleTo(3, Decimal::HALFDOWN) == Chain("2.079") )
	    cout << "ok " << checkCount << " - mul with half down rounding down" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with half down rounding down" << endl;
	checkCount++;

	// 28

	Decimal yy1("1.125");
	Decimal yy2("1.75");
	
	Decimal yy3 = yy1.mul(yy2);

	if ( yy1.mul(yy2).scaleTo(3, Decimal::HALFDOWN) == Chain("1.969") )
	    cout << "ok " << checkCount << " - mul with half down rounding up" << endl;
	else
	    cout << "not ok " << checkCount << " - mul with half down rounding up" << endl;
	checkCount++;

	
	// 29

	Decimal n1("0.01304");
	
	// cout << "N1=" << n1.toChain() << endl;
	
	Decimal n2("0.00");


	// cout << "N2=" << n2.toChain() << endl;
	// cout << "N2=" << n2.scaleTo(1).toChain() << endl;
	// cout << "N2=" << n2.scaleTo(5).toChain() << endl;
	
	int decDim=2;
	
	Decimal n3 = n1.mul(n2);

	// cout << "XXN3=" << n3.toChain() << endl;
	
	if ( n3.toChain() == Chain("0.0000000") )
	    cout << "ok " << checkCount << " - zero scaling" << endl;
	else
	    cout << "not ok " << checkCount << " - zero scaling" << endl;
	checkCount++;


	// 30
	
	// cout << "Scaling : " << n3.toChain() << endl;
	Decimal n4 = n3.scaleTo(decDim, Decimal::DOWN);

	if ( n4.toChain() == Chain("0.00") )
	    cout << "ok " << checkCount << " - zero scaling" << endl;
	else
	    cout << "not ok " << checkCount << " - zero scaling" << endl;
	checkCount++;

	
    }
    catch (Exception e)
    {

	Chain msg;
	e.pop(msg);
	cout << "not ok " << checkCount << " - " << msg << endl;
	return 1;
    }

    return 0;

}

