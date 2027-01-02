/***************************************************************************
                          strnode.cpp  -  description
                             -------------------
    begin                : Wed Oct 3 2001
    copyright            : (C) 2001 by Dannel Albert
    email                : dalbert@capitol-college.edu
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "strnode.h"

using namespace std;

StrNode::StrNode(string s, StrNode* n, StrNode* p)
{
  data = s;
  next = n;
  prev = p;
}
/*
StrNode::~StrNode()
{
}
*/