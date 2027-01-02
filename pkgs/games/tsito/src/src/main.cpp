#include	"Options.h"
#include	"Interface.h"
#include	"Engine.h"
#include	"Move.h"
#include	"Board.h"
#include	"Lawyer.h"
#include	"Controller.h"
/*
 * main.cpp (c) Noah Roberts 2003-03-01
 */
#include	<iostream>
#include	<list>
using namespace std;

int main(int argc, char **argv)
{
  // Initialize
  Controller	*controller = new Controller(argc, argv);

  // Play...
  controller->run();

  // Exit...
  return 0;
}
