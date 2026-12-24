/////////////////////////////////////////////////////////////////////////////// 
// 
// Screen.cc 
// --------- 
// Next generation curses based screen implementation 
// 
// Design and Implementation by Bjoern Lemke 
// 
// (C)opyright 2017-2022 Bjoern Lemke 
// 
// IMPLEMENTATION MODULE 
// 
// Class: Screen 
// 
// Description: Cursor based curses screen implementation 
// 
// Status: CLEAN 
// 
/////////////////////////////////////////////////////////////////////////////// 


#include <stdio.h> 
#include <stdlib.h> 
#include <unistd.h> 

#include "Screen.h"
#include "Tokenizer.h"
#include "Sleeper.h" 

#define COL_HEADER_PASSIVE 1 
#define COL_HEADER_ACTIVE 2 
#define COL_TITLE 3 
#define COL_CONTENT 4
#define COL_SELECTED 5

// advanced color map
#define COL_BLUE 6
#define COL_GREEN 7
#define COL_YELLOW 8
#define COL_RED 9
#define COL_INPUT 10

#define LEFTOFFSET 1 
#define TOPOFFSET 1 

#define KEY_TAB 9 
#define KEY_RETURN 10 
#define KEY_ESC 27 
#define KEY_DEL 127

#define INPUT_TYPE_STRING "S" 
#define INPUT_TYPE_ID "I" 
#define INPUT_TYPE_NUMBER "N" 
#define INPUT_TYPE_PWD "P"
#define INPUT_TYPE_MENU "M" 

#define CUR_ROW_OFFSET 3 
#define CUR_COL_OFFSET 20 
#define OK_COL_POS 2
#define ABORT_COL_POS 9

#define DEFAULT_TIMEOUT 3000
#define FORMSELECT_TITLE "Selection"

#define KEY_BACKSPACE_WIN 8

#define min(a, b) (((a) < (b)) ? (a) : (b))

static Chain _statusLine;

static void refreshStatus();
static void getKeyValue(const Chain& s, Chain& key, Chain& value);
static void calcOffset(WINDOW* parent, unsigned& starty, unsigned& startx, unsigned fraction = 3);


//////////////////////////
// Screen::Menu methods //
//////////////////////////


void Screen::Panel::setStatus(const Chain& status)
{
    _statusLine = status;
     refreshStatus();
}

////////////////
// Menu Panel //
////////////////

Screen::Menu::Menu() : Panel(0) 
{
    _menuSelected = 0;
}

Screen::Menu::~Menu()
{
}

void Screen::Menu::regItem(const Chain& name, Panel *pPanel) 
{ 
    _menu.Insert(MenuItem(name, pPanel));
} 

void Screen::Menu::show(bool doRec)
{

    wclear(stdscr);

    keypad(stdscr, TRUE);
    
    MenuItem *pMI = _menu.First(); 
    unsigned idx=0;
    unsigned colno=0;
    while ( pMI ) 
    {	
        if ( _menuSelected == idx ) 
        { 
            attron(A_REVERSE); 
            color_set(COL_HEADER_ACTIVE, NULL); 
        } 
        else 
        { 
            color_set(COL_HEADER_PASSIVE, NULL); 
        }
	
        mvwprintw(stdscr, 0, colno, "%s", (char*)pMI->getName()); 
        colno += pMI->getName().length() + 1; 
        attroff(A_REVERSE); 
	
        idx++; 
        pMI=_menu.Next(); 
    }

    refreshStatus();
    
    wrefresh(stdscr);
}

WINDOW* Screen::Menu::getWindow()
{
    return stdscr;
}

void Screen::Menu::handleKey(unsigned c)
{
    switch(c) 
    { 
    case KEY_RIGHT: 
	if ( _menuSelected < _menu.Size()-1 ) 
	    _menuSelected++; 
	else 
	    _menuSelected = 0;
	break; 
    case KEY_LEFT: 
	if ( _menuSelected > 0  ) 
	    _menuSelected--; 
	else 
	    _menuSelected = _menu.Size()-1; 
	break; 
    case KEY_RETURN: 
    {
	_pNext = _menu[_menuSelected].getPanel();
	return;
    }
    default:
    {	
	_pNext = onKey(c);
	return;
    }
    }

    _pNext = this;    
} 

/////////////////////////////
// Screen::Message methods //
/////////////////////////////

Screen::Message::Message(Screen::Panel *pParent) : Panel(pParent) 
{
    _msgwin = 0;
}

Screen::Message::~Message()
{
    if ( _msgwin != 0 )
	delwin(_msgwin);
}

void Screen::Message::setInfo(const Chain& title, const Chain& msg, unsigned height)
{
    _title = title;
    _msg = msg;
    
    _width = _title.length();

    if ( height > 0 )
	_height=height; 
    else
	_height=0;
  
    Tokenizer t(_msg, Chain("\n"));
    Chain l;
    _msgHeight = 0;
    while ( t.nextToken(l))
    {
	if ( height == 0 )
	    _height++;
	if ( (unsigned)l.length() > _width )
	    _width = (unsigned)l.length();
	_msgHeight++;
    }
    
    _height+=4;
    
    _width+=3;
    _offset=0;
}

void Screen::Message::show(bool doRec)
{

    if ( doRec )
	_pParent->show(doRec);
    
    unsigned startx = 0, starty = 0;
    calcOffset(_pParent->getWindow(), starty, startx);


    // since message window width and height may have changed we allocate new window
    if ( _msgwin != 0 )
	delwin(_msgwin);
    
    _msgwin = newwin( _height, _width, starty, startx);

    wclear(_msgwin);

    keypad(_msgwin, TRUE);
  
    wattron(_msgwin, A_BOLD);
    mvwprintw(_msgwin, 1, 2, "%s", (char*)_title);
    wattroff(_msgwin, A_BOLD);
    box(_msgwin, 0, 0);

    Tokenizer t(_msg, Chain("\n"));
    unsigned lno=3;
    unsigned lineNo = 0;
    Chain l;
    while ( t.nextToken(l))
    {
	if ( lineNo >= _offset && lno < _height - 1)
	{
	    mvwprintw(_msgwin, lno, 2, "%s", (char*)l);
	    lno++;
	}
	lineNo++;
    }

    wrefresh(_msgwin);
}

void Screen::Message::handleKey(unsigned c)
{
    switch ( c )
    {
    case KEY_RESIZE:
    {
	 unsigned yoff = 0, xoff = 0;
	 calcOffset(_pParent->getWindow(), yoff, xoff);
	 mvwin(_msgwin, yoff, xoff);
	_pParent->handleKey(c);
	return;
    }
    case KEY_UP:
	if ( _offset > 0 )
	    _offset--;
	_pNext = this;
	// setStatus("Offset = " + Chain(_offset));
	return;
    case KEY_DOWN:
	if ( _offset < _msgHeight - _height + 4 )
	    _offset++;
	_pNext = this;
	// setStatus("Offset = " + Chain(_offset));
	return;
    default:
	_pNext = _pParent;
    }
}

WINDOW* Screen::Message::getWindow()
{
    return _msgwin;
}

////////////////////////////
// Screen::Select methods //
////////////////////////////

Screen::Select::Select(Screen::Panel *pParent) : Panel(pParent) 
{ 
    _selectwin = 0;
    _pError = new Message(pParent);
}

Screen::Select::~Select()
{    if ( _selectwin != 0 )
	delwin(_selectwin);
    delete _pError;
}

void Screen::Select::setItems( const Chain& title, unsigned maxLen, const ListT<Chain>& items)
{
    _title = title;
    _items = items;

    _width = maxLen + 3; // _title.length() + 3;
    
    Chain *pS = _items.First();
    while ( pS )
    {
	Chain key, value;
	getKeyValue(*pS, key, value);
	_width = (unsigned)key.length() + 3 > _width ? key.length() + 3 : _width;   
	pS = _items.Next();
    }
    
    _height = _items.Size() + 4;
    _highlight=1;
}

void Screen::Select::show(bool doRec)
{
    if ( doRec )
	_pParent->show(doRec);

    unsigned startx = 0, starty = 0;
    calcOffset(_pParent->getWindow(), starty, startx);

    if ( _selectwin == 0 )    
    	_selectwin = newwin( _height, _width, starty, startx);

    wclear(_selectwin);
    
    keypad(_selectwin, TRUE);

    wattron(_selectwin, A_BOLD);
    mvwprintw(_selectwin, 1, 2, "%s", (char*)_title);
    wattroff(_selectwin, A_BOLD);
    unsigned x = 2;
    unsigned y = 3;
    box(_selectwin, 0, 0);
    for(unsigned i = 0; i < (unsigned)_items.Size(); ++i)
    {	
	Chain key, value;

	getKeyValue(_items[i], key, value);
	
	if (_highlight == i + 1) /* High light the present choice */
	{	
	    wattron(_selectwin, A_REVERSE);
	    mvwprintw(_selectwin, y, x, "%s", (char*)key);
	    wattroff(_selectwin, A_REVERSE);
	}
	else
	    mvwprintw(_selectwin, y, x, "%s", (char*)key);
	++y;
    }
    wrefresh(_selectwin);
}

void Screen::Select::handleKey(unsigned c)
{
    switch(c)
    {	
    case KEY_UP:
    {
	if (_highlight == 1)
	    _highlight = _items.Size();
	else
	    --_highlight;
	break;
    }
    case KEY_DOWN:
    {
	if(_highlight == _items.Size() )
	    _highlight = 1;
	else 
	    ++_highlight;
	break;
    }
    case KEY_RESIZE:
    {
	unsigned startx = 0, starty = 0;
	calcOffset(_pParent->getWindow(), starty, startx);
	mvwin(_selectwin, starty, startx);
	_pParent->handleKey(c);
	break;  
    }    
    case KEY_RETURN:
    {
	delwin(_selectwin);
	_selectwin=0;
	_pNext = onSelect(_highlight);
	return;
    }	
    case KEY_ESC:
    {
	delwin(_selectwin);
	_selectwin=0;
	_pNext = _pParent;
	return;
    }
    }    
    _pNext = this;
}

void Screen::Select::setSelectedKey(const Chain& key)
{
    for(unsigned i = 0; i < (unsigned)_items.Size(); ++i)
    {	
	Chain k, v;	
	getKeyValue(_items[i], k, v);
	
	if ( k == key )
	{
	    _highlight = i + 1;
	    return;
	}
    }
}

Chain Screen::Select::getSelectedKey()
{
    Chain key, value;
    getKeyValue(_items[_highlight-1], key, value);
    return key;
}

Chain Screen::Select::getSelectedValue()
{
    Chain key, value;
    getKeyValue(_items[_highlight-1], key, value);
    return value;
}

WINDOW* Screen::Select::getWindow()
{
    return _selectwin;
}

Screen::Panel* Screen::Select::setError(const Chain& title, const Chain& msg)
{
    _pError->setInfo(title, msg);
    return _pError;
}

//////////////////////////
// Screen::Grid methods //
//////////////////////////

Screen::Grid::Grid(Screen::Panel *pParent) : Screen::Panel(pParent)
{
    _isSelectable=true;
    _rowSelected=1;
    _vStart=1;
    _gridwin = 0;
    _pError = new Message(pParent);
}

Screen::Grid::~Grid()
{
    if ( _gridwin != 0 )
	delwin(_gridwin);
    delete _pError;
}

void Screen::Grid::setSchema(const Chain& title, const ListT<Chain>& gridSchema, const ListT<GridColor>& colorMap, unsigned height)
{
    _title = title;
    _schema = gridSchema;
    _colorMap = colorMap;
    
    _numCol=2;
    Chain *pA = _schema.First();
    while ( pA )
    {
	Chain attr, attrLen;
	getKeyValue(*pA, attr, attrLen);
	
	_numCol = _numCol + attrLen.truncLeft("r").truncLeft("l").asUnsigned();	    
	pA = _schema.Next();
    }
    _initHeight = height;
}
    
void Screen::Grid::handleKey(unsigned c)
{
    _curStat=0;
    
    switch(c)
    {	
    case KEY_UP:
    {
	if ( _isSelectable )
	{
	    if ( _rowSelected > 1 )
	    {
		if (_vStart >= _rowSelected && _vStart > 0)
		    _vStart--;
		else
		    _curStat=1;
		_rowSelected--;
	    }
	}
	break;
    }
    case KEY_DOWN:
    {
	if ( _isSelectable )
	{
	    if ( _rowSelected < _table.Size() )
	    {
		if ( _rowSelected >= _height + _vStart - 1 )
		    _vStart++;
		else
		    _curStat=2;
		_rowSelected++;
	    }
	}
	break;
    }
    case KEY_RETURN:
    {
	_pNext = onSelect(_rowSelected);
	return;
    }
    case KEY_ESC:
    {
	if ( _gridwin != 0 )
	    delwin(_gridwin);
	_gridwin=0;
	_pNext = _pParent;
	return;
    }
    case KEY_RESIZE:
    {	
	int height = 0, width = 0;
	getmaxyx(stdscr, height, width);

	if ( _initHeight == 0 || _initHeight > height )
	{
	    _height=height-6;
	}
	else
	{
	    _height=_initHeight;
	}      
	
	wresize(_gridwin, _height+3, _numCol + 2);

	_pParent->handleKey(c);
	_pNext = this;
	return;
    }
    default:
    {	
	_pNext = onKey(c, _rowSelected);
	return;
    }
    }
    _pNext = this;
}

void Screen::Grid::show(bool doRec)
{
    // this is a refresh optimization
    // in case of cursor up/down move inside grid, we just have to refresh
    // selected and previous selected grid row
    if ( _curStat == 1 )
    {
	refreshRow(_rowSelected+1, _rowSelected-_vStart+3);
	refreshRow(_rowSelected, _rowSelected-_vStart+2);
	_curStat=0;
	return;
    }
    else if ( _curStat == 2 )
    {
	refreshRow(_rowSelected-1, _rowSelected-_vStart+1);
	refreshRow(_rowSelected, _rowSelected-_vStart+2);
	_curStat=0;
	return;
    }
    
    // since parent grid may overlap for grid panels, we make a recursive refesh in any case
    _pParent->show(true);
    
    int height = 0, width = 0;
    getmaxyx(stdscr, height, width);

    // if grid columns to wide, we cannot print
    if ( width < _numCol + 2 )
      return;
    
    if ( _initHeight == 0 || _initHeight > height )
    {
	_height=height-6;
    }
    else
    {
	_height=_initHeight;
    }

    if ( _gridwin == 0 )
    {
	_gridwin = newwin( _height + 3, _numCol + 2, 2, 1);
	keypad(_gridwin, TRUE);	
    }

    wclear(_gridwin);
    box(_gridwin, 0, 0);

    _table = getData();
   
    if ( _gridwin == NULL )
      return;

    if ( _isSelectable == false || _rowSelected > _table.Size() )
    {
	_rowSelected=1;
	_vStart=1;
    }

    unsigned colno=2;
    unsigned rowno=1;

    wcolor_set(_gridwin, COL_TITLE, NULL);	
    wattron(_gridwin, A_BOLD);
    
    mvwprintw(_gridwin, 0, 2, "%s", (char*)_title);
    
    Chain *pA = _schema.First();
    while ( pA )
    {
	Chain attr, lenInfo;
	getKeyValue(*pA, attr, lenInfo);

	unsigned attrLen = lenInfo.truncLeft("r").truncLeft("l").asUnsigned();
	
	if ( lenInfo[0] == 'l' )
	    mvwprintw(_gridwin, rowno, colno, "%s", (char*)attr);
	else
	{
	    unsigned offset = attrLen - attr.length();
	    mvwprintw(_gridwin, rowno, colno+offset, "%s", (char*)attr);
	}
	colno = colno + attrLen;
	
	pA = _schema.Next();
    }
	
    rowno++;
    
    wattroff(_gridwin, A_BOLD);
    wcolor_set(_gridwin, COL_CONTENT, NULL);
    
    unsigned tabRow=_vStart;
    unsigned numRow = min(_table.Size() - tabRow + 1, _height );
    
    while ( tabRow < numRow + _vStart)
    {
	refreshRow(tabRow, rowno);
	
	tabRow++;
	rowno++;
    }    
    wrefresh(_gridwin);
}

void Screen::Grid::refreshRow(unsigned tabRow, unsigned rowno)
{
    unsigned colno=2;
    
    unsigned rowColor = COL_CONTENT;
    
    if ( _rowSelected == tabRow && _isSelectable )
    {
	wcolor_set(_gridwin, COL_SELECTED, NULL);
	wattron(_gridwin, A_REVERSE);
	rowColor = COL_SELECTED;
    }
    
    Chain *pA = _schema.First();
    Chain *pVal = _table[tabRow-1].First();
    while ( pA && pVal )
    {		       
	GridColor *pTC = _colorMap.Find(GridColor(*pVal));	       
	if ( pTC )
	{
	    switch ( pTC->getCode() )
	    {
	    case SC_BLUE:
		wcolor_set(_gridwin, COL_BLUE, NULL);
		break;
	    case SC_GREEN:
		wcolor_set(_gridwin, COL_GREEN, NULL);
		break;
	    case SC_RED:
		wcolor_set(_gridwin, COL_RED, NULL);
		break;
	    case SC_YELLOW:
		wcolor_set(_gridwin, COL_YELLOW, NULL);
		break;			
	    }
	}
	
	Chain attr, lenInfo;
	getKeyValue(*pA, attr, lenInfo);

	unsigned attrLen = lenInfo.truncLeft("r").truncLeft("l").asUnsigned();
		    
	if ( lenInfo[0] == 'l' )
	{	    
	    mvwprintw(_gridwin, rowno, colno, "%s", (char*)*pVal);
	}
	else
	{
	    unsigned offset = attrLen - pVal->length();
	    mvwprintw(_gridwin, rowno, colno+offset, "%s", (char*)*pVal);	    
	}
	
	colno = colno + attrLen;
	
	wcolor_set(_gridwin, rowColor, NULL);
	
	pVal = _table[tabRow-1].Next();
	
	pA = _schema.Next();
    }
    
    if ( _rowSelected == tabRow && _isSelectable )
    {		
	wcolor_set(_gridwin, COL_CONTENT, NULL);
	wattroff(_gridwin, A_REVERSE); 		
    }
}
    
WINDOW* Screen::Grid::getWindow()
{
    return _gridwin;
}

Screen::Panel* Screen::Grid::setError(const Chain& title, const Chain& msg)
{
    _pError->setInfo(title, msg);
    return _pError;
}

/////////////////////////////
// Screen::Confirm methods //
/////////////////////////////

Screen::Confirm::Confirm(Screen::Panel *pParent) : Screen::Panel(pParent)
{
    _confwin = 0;
    _pError = new Message(pParent);
}

Screen::Confirm::~Confirm()
{
    if ( _confwin != 0 )
	delwin(_confwin);
    delete _pError;
}

void Screen::Confirm::setInfo(const Chain& title, const Chain& details)
{  
    _title = title;
    _details = details;
    
    _width = max(title.length(), details.length()) + 5; 
    _height = 7;
    
    _confVal = 0;
    
    _curRow = 5; 
    _curCol = OK_COL_POS;
}

void Screen::Confirm::show(bool doRec)
{
    if ( doRec )
	_pParent->show(doRec);

    unsigned startx = 0, starty = 0;
    calcOffset(_pParent->getWindow(), starty, startx);

    if ( _confwin == 0 )
	_confwin = newwin( _height, _width, starty, startx);

    wclear(_confwin);
    keypad(_confwin, TRUE);

    wattron(_confwin, A_BOLD);
    mvwprintw(_confwin, 1, 2, "%s", (char*)_title);
    wattroff(_confwin, A_BOLD);

    if ( _details != Chain() )
    {
	mvwprintw(_confwin, 3, 2, "%s", (char*)_details);
    }

    box(_confwin, 0, 0); 

    curs_set(0);
    if ( _curCol == OK_COL_POS )
    {
	wattron(_confwin, A_REVERSE);
	mvwprintw(_confwin, _curRow, _curCol, "OK");
	wattroff(_confwin, A_REVERSE);
	mvwprintw(_confwin, _curRow, _curCol+7, "Abort");
    }
    else if ( _curCol == ABORT_COL_POS )
    {
	mvwprintw(_confwin, _curRow, _curCol-7, "OK");
	wattron(_confwin, A_REVERSE);
	mvwprintw(_confwin, _curRow, _curCol, "Abort");
	wattroff(_confwin, A_REVERSE);
    }
    
    wmove(_confwin, _curRow, _curCol);    
    wrefresh(_confwin);
}

void Screen::Confirm::handleKey(unsigned c)
{
    switch(c)
    {	
    case KEY_RESIZE:
    {
	unsigned startx = 0, starty = 0;
	calcOffset(_pParent->getWindow(), starty, startx);
	mvwin(_confwin, starty, startx);
	_pParent->handleKey(c);
	break;  
    }
    case KEY_TAB:
    case KEY_DOWN:
    case KEY_UP:
    case KEY_LEFT:
    case KEY_RIGHT:
	if ( _curCol == OK_COL_POS )
		_curCol = ABORT_COL_POS;
	else if ( _curCol == ABORT_COL_POS )
	    _curCol = OK_COL_POS;
	break; 
	
    case KEY_RETURN:
    {
	delwin(_confwin);
	_confwin=0;
	if ( _curCol == OK_COL_POS )
	    _pNext = onConfirm();
	else
	    _pNext = onCancel();
	return;
    }
    case KEY_ESC:
    {
	delwin(_confwin);
	_confwin=0;
	_pNext = _pParent;
	return;
    }
    }

    _pNext = this;
}

WINDOW* Screen::Confirm::getWindow()
{
    return _confwin;
}

Screen::Panel* Screen::Confirm::setError(const Chain& title, const Chain& msg)
{
    _pError->setInfo(title, msg);
    return _pError;
}

//////////////////////////
// Screen::Form methods //
//////////////////////////

Screen::Form::Form(Screen::Panel *pParent) : Screen::Panel(pParent)
{
    _curRow = 5; 
    _curCol = OK_COL_POS;  

    // init array
    for(unsigned i = 0; i < VAL_MAX_NUM; i++)
    {
	for(unsigned j = 0; j < VAL_MAX_LEN; j++)
	    _inputArray[i][j]=0;
	_vposArray[i]=0;
    }

    _formwin = 0;
    _pSelect = new FormSelect((Screen::Panel*)this);
    _pError = new Message(pParent);
}

Screen::Form::~Form()
{
    if ( _formwin != 0 )
	delwin(_formwin);
    delete _pSelect;
    delete _pError;
}

void Screen::Form::setAttrList(const Chain& title, const ListT<Chain>& attrList, unsigned maxVisible)
{
    _title = title;        
    _attrList = attrList;
    _maxVisible = maxVisible;
    
    _height = _attrList.Size() + CUR_ROW_OFFSET + 3;
    
    _colOffset = 0;
    _width = 0;
    
    for(unsigned i = 0; i < _attrList.Size(); ++i)
    {
	Chain attr, type, value;
	unsigned maxLen;
	getAttrTypeValue(_attrList[i], attr, type, maxLen, value);
	_maxLenArray[i] = maxLen;
	
	if ( (char*)value )
	{	    
	    if ( type == Chain(INPUT_TYPE_MENU) )
	    {
		Tokenizer t1(value, LISTSEPTOKEN);
		Chain menuItem;
		// first token is active value
		if ( t1.nextToken(menuItem))
		{
		    Tokenizer t2(menuItem, VALSEPTOKEN);
		    Chain v;
		    if ( t2.nextToken(v))
			value = v;
		}
	    }
	    
            for(unsigned j = 0; j < (unsigned)value.length(); j++)
                _inputArray[i][j]=value[j];
            for(unsigned j = (unsigned)value.length(); j < VAL_MAX_LEN; j++)
                _inputArray[i][j]=0;
	}
	else
	{
	    _inputArray[i][0]=0;
	}

	if ( _colOffset < (unsigned)attr.length() )
	    _colOffset = attr.length();
	
	if ( _width < _maxVisible + (unsigned)attr.length() )
	    _width = _maxVisible + attr.length();
    }
    
    _width+=8;
    _colOffset+=4;
    
    reset();
}

void Screen::Form::reset()
{
    _curRow = CUR_ROW_OFFSET;
    _curCol = _colOffset;
}

void Screen::Form::setValueList(const ListT<Chain>& valList)
{
    for(unsigned i = 0; i < (unsigned)_attrList.Size(); ++i)
    {
	Chain attr, type, defValue;
	unsigned maxLen;
	getAttrTypeValue(_attrList[i], attr, type, maxLen, defValue);

	Chain value = valList[i];
	
	if ( (char*)value )
	{
	    if ( type == Chain(INPUT_TYPE_MENU) )
	    {
		Chain menuKey;
		getListKey(defValue, value, menuKey);
		value = menuKey;
	    }
            for(unsigned j = 0; j < (unsigned)value.length(); j++)
                _inputArray[i][j]=value[j];
            for(unsigned j = (unsigned)value.length(); j < VAL_MAX_LEN; j++)
                _inputArray[i][j]=0;
	}
	else
	{
	    _inputArray[i][0]=0;
	}
    }
}

void Screen::Form::clear()
{
    for(unsigned i = 0; i < (unsigned)_attrList.Size(); ++i)
    {
	Chain attr, type, defValue;
	unsigned maxLen;
	getAttrTypeValue(_attrList[i], attr, type, maxLen, defValue);

	if ( type == Chain(INPUT_TYPE_MENU) )
	{
	    Chain menuKey;

	    Tokenizer t1(defValue, LISTSEPTOKEN);
	    Chain menuItem;
	    while ( t1.nextToken(menuItem))
	    {
		Tokenizer t2(menuItem, VALSEPTOKEN);	      
		t2.nextToken(menuKey);	
	    }	   
	    for(unsigned j = 0; j < (unsigned)menuKey.length(); j++)
		_inputArray[i][j]=menuKey[j];	    
	}
	else
	{
	    _inputArray[i][0]=0;
	}
    }
}

void Screen::Form::show(bool doRec)
{
    if ( doRec )
	_pParent->show(doRec);

    curs_set(0);

    unsigned startx = 0, starty = 0;
    calcOffset(_pParent->getWindow(), starty, startx, 4);
            
    if ( _formwin == 0 )
	_formwin = newwin( _height, _width, starty, startx);

    wclear(_formwin);   
	
    wcolor_set(_formwin, COL_CONTENT, NULL);
    keypad(_formwin, TRUE);
	
    wattron(_formwin, A_BOLD);
    mvwprintw(_formwin, 1, 2, "%s", (char*)_title);
    wattroff(_formwin, A_BOLD);
    unsigned x = 2;
    unsigned y = CUR_ROW_OFFSET;
    box(_formwin, 0, 0);
    for(unsigned i = 0; i < (unsigned)_attrList.Size(); ++i)
    {	
	Chain attr, type, value;
	unsigned maxLen;
	getAttrTypeValue(_attrList[i], attr, type, maxLen, value);
	
	mvwprintw(_formwin, y, x, "%s", (char*)attr);
	mvwprintw(_formwin, y, _colOffset - 2, ":");
	    
	if ( type == Chain(INPUT_TYPE_MENU) )
	{
	    wcolor_set(_formwin, COL_TITLE, NULL);
	    
	    wattron(_formwin, A_BOLD);
	    
	    // cleanup first
	    unsigned j = 0;
	    while ( j < maxLen )
	    {
		mvwprintw(_formwin, y, _colOffset + j, "%c", ' ');
		j++;
	    }
	    
	    mvwprintw(_formwin, y, _colOffset, "%s", (char*)_inputArray[i]);
	    
	    wattroff(_formwin, A_BOLD);
	    wcolor_set(_formwin, COL_CONTENT, NULL);
	}
	else
	{	    
	    wattron(_formwin, A_UNDERLINE);
	    wcolor_set(_formwin, COL_INPUT, NULL);
	    for(unsigned j = 0; j < min(maxLen, _maxVisible); ++j)
		mvwprintw(_formwin, y, _colOffset + j, " ");
	    if ( _inputArray[i][0] )
	    {
		if ( type == Chain(INPUT_TYPE_PWD) )
		{
		    unsigned j=0;
		    while ( _inputArray[i][j] != 0 )
		    {
			mvwprintw(_formwin, y, _colOffset + j, "%c", '*');
			j++;
		    }
		}
		else
		{
		    unsigned j=_vposArray[y - CUR_ROW_OFFSET];			
		    unsigned pos=0;
		    while ( _inputArray[i][j] != 0 && j < _vposArray[y - CUR_ROW_OFFSET] + _maxVisible )
		    {
			mvwprintw(_formwin, y, _colOffset+pos, "%c", _inputArray[i][j]);
			j++;
			pos++;
		    }			
		}
	    }		
	    wattroff(_formwin, A_UNDERLINE);
	    wcolor_set(_formwin, COL_CONTENT, NULL);
	}	
	++y;
    }
    y++;
    
    wattron(_formwin, A_BOLD);
    mvwprintw(_formwin, y, x, "Ok     Abort");
    wattroff(_formwin, A_BOLD);
	
    if ( _curRow == _attrList.Size() + CUR_ROW_OFFSET + 1 )
    {
	wattron(_formwin, A_BOLD);
	curs_set(0);
	if ( _curCol == OK_COL_POS )
	{
	    wattron(_formwin, A_REVERSE);
	    mvwprintw(_formwin, _curRow, _curCol, "OK");
	    wattroff(_formwin, A_REVERSE);
	    mvwprintw(_formwin, _curRow, _curCol+7, "Abort");
	}
	else if ( _curCol == ABORT_COL_POS )
	{
	    mvwprintw(_formwin, _curRow, _curCol-7, "OK");
	    wattron(_formwin, A_REVERSE);
	    mvwprintw(_formwin, _curRow, _curCol, "Abort");
	    wattroff(_formwin, A_REVERSE);
	}
	wattroff(_formwin, A_BOLD);
    }
    else
    {
	curs_set(1);
	wattron(_formwin, A_BOLD);
	mvwprintw(_formwin, y, x, "Ok     Abort");
	wattroff(_formwin, A_BOLD);	    	    
    }

    wmove(_formwin, _curRow, _curCol);
    wrefresh(_formwin);
}

void Screen::Form::getAttrTypeValue(const Chain& s, Chain& attr, Chain& type, unsigned& maxLen, Chain& value)
{
    Tokenizer t(s, ATTRSEPTOKEN);
    Chain v;
    t.nextToken(attr);
    t.nextToken(type);
    
    Chain maxLenStr;
    t.nextToken(maxLenStr);
    maxLen = maxLenStr.asUnsigned();
    
    t.nextToken(value);
}

void Screen::Form::getListKey(const Chain& s, const Chain& value, Chain& key)
{    
    Tokenizer t1(s, LISTSEPTOKEN);
    Chain menuItem;
    while ( t1.nextToken(menuItem))
    {
	Tokenizer t2(menuItem, VALSEPTOKEN);
	Chain menuKey;
	t2.nextToken(menuKey);
	Chain menuValue;
	t2.nextToken(menuValue);
	
	if ( menuValue == value )
	{
	    key = menuKey;
	    return;
	}
    }
}

void Screen::Form::getListValue(const Chain& s, const Chain& key, Chain& value)
{    
    Tokenizer t1(s, LISTSEPTOKEN);	
    Chain menuItem;
    while ( t1.nextToken(menuItem))
    {
	Tokenizer t2(menuItem, VALSEPTOKEN);
	Chain menuKey;
	while ( t2.nextToken(menuKey))
	{
	    if ( menuKey == key )
	    {
		t2.nextToken(value);
		return;
	    }
	}
    }
}

void Screen::Form::handleKey(unsigned c)
{
    switch(c)
    {
    case KEY_UP:
	unsigned prevCurRow, prevCurCol;
	prevCursorPos(_attrList.Size(), _colOffset, _curRow, _curCol, prevCurRow, prevCurCol);
	_curRow = prevCurRow;
	_curCol = prevCurCol;
	break;
    case KEY_DOWN:
    case KEY_TAB:	
	unsigned nextCurRow, nextCurCol;
	nextCursorPos(_attrList.Size(), _colOffset, _curRow, _curCol, nextCurRow, nextCurCol, 0);
	_curRow = nextCurRow;
	_curCol = nextCurCol;
	break;
    case KEY_LEFT:
	if ( _curRow < _attrList.Size() + CUR_ROW_OFFSET
	     && _vposArray[_curRow - CUR_ROW_OFFSET] > 0 )
	{
	    _vposArray[_curRow - CUR_ROW_OFFSET]--;
	}
	else if ( _curRow < _attrList.Size() + CUR_ROW_OFFSET
		  && _curCol > _colOffset )
	{
	    _curCol--;
	}
	else if ( _curRow == _attrList.Size() + CUR_ROW_OFFSET + 1 )
	{
	    unsigned prevCurRow, prevCurCol;
	    prevCursorPos(_attrList.Size(), _colOffset, _curRow, _curCol, prevCurRow, prevCurCol);
	    _curRow = prevCurRow;
	    _curCol = prevCurCol;
	}
	break;
    case KEY_RIGHT:
    {	  	    
	if ( _curRow < _attrList.Size() + CUR_ROW_OFFSET
	     && _inputArray[_curRow - CUR_ROW_OFFSET][_curCol - _colOffset + _vposArray[_curRow - CUR_ROW_OFFSET]] != 0)
	{
	    if ( _curCol < _colOffset + _maxVisible )
	    {
		_curCol++;
	    }
	    else if ( _curRow < _attrList.Size() + CUR_ROW_OFFSET
		      && _curCol >= _colOffset + _maxVisible
		      && _vposArray[_curRow - CUR_ROW_OFFSET] + _maxVisible < _maxLenArray[_curRow - CUR_ROW_OFFSET] )
	    {
		_vposArray[_curRow - CUR_ROW_OFFSET]++;
	    }
	}
	else if ( _curRow == _attrList.Size() + CUR_ROW_OFFSET + 1 )
	{
	    unsigned prevCurRow, prevCurCol;
	    nextCursorPos(_attrList.Size(), _colOffset, _curRow, _curCol, prevCurRow, prevCurCol, 0);
	    _curRow = prevCurRow;
	    _curCol = prevCurCol;
	}
	break;
    }
    case KEY_RETURN:
    {
	if ( _curRow == _attrList.Size() + CUR_ROW_OFFSET + 1 )
	{
	    delwin(_formwin);
	    _formwin=0;
	    
	    if ( _curCol == OK_COL_POS )
	    {
		ListT<Chain> valList = getValues();
		_pNext = onConfirm(valList);
	    }
	    else if ( _curCol == ABORT_COL_POS )
		_pNext = onCancel();
	    
	}
	else
	{
	    Chain attr, type, value;
	    unsigned maxLen;
	    getAttrTypeValue(_attrList[_curRow-CUR_ROW_OFFSET], attr, type, maxLen, value);
	    if ( type == Chain(INPUT_TYPE_MENU))
	    {		    
		Tokenizer t(value, LISTSEPTOKEN);
		
		ListT<Chain> menu;
		Chain menuItem;
		
		// first value is just active value
		t.nextToken(menuItem);
		
		while ( t.nextToken(menuItem))
		{
		    menu.Insert(menuItem);
		}
		
		Chain selectKey;
		Chain selectValue;

		_pSelect->setup(Chain(FORMSELECT_TITLE), maxLen,  menu, _inputArray[_curRow-CUR_ROW_OFFSET]);
		
		_pNext = _pSelect;	
            }
	}
	return;
    }
    case KEY_DEL:
    case KEY_BACKSPACE:
    case KEY_BACKSPACE_WIN:
    {
	Chain attr, type, value;
	unsigned maxLen;
	getAttrTypeValue(_attrList[_curRow-CUR_ROW_OFFSET], attr, type, maxLen, value);
	if ( type != Chain(INPUT_TYPE_MENU))
	{
	    if ( _curCol > _colOffset && _vposArray[_curRow - CUR_ROW_OFFSET] == 0 )
		_curCol--;
	    else if ( _vposArray[_curRow - CUR_ROW_OFFSET] > 0 )
		_vposArray[_curRow - CUR_ROW_OFFSET]--;
	    
	    for ( unsigned i=_curCol-_colOffset + _vposArray[_curRow - CUR_ROW_OFFSET];
		  i<VAL_MAX_LEN;
		  i++)
		_inputArray[_curRow-CUR_ROW_OFFSET][i] = _inputArray[_curRow-CUR_ROW_OFFSET][i+1];
	}
	break;
    }
    case KEY_ESC:
    {
	delwin(_formwin);
	_formwin=0;
	_pNext = _pParent;
	return;
    }
    case KEY_RESIZE:
    {
	unsigned startx = 0, starty = 0;
	calcOffset(_pParent->getWindow(), starty, startx, 4);
	mvwin(_formwin, starty, startx);
	_pParent->handleKey(c);
	_pNext = this;
	return;
    }
    default:
    {
	if ( _curRow < _attrList.Size() + CUR_ROW_OFFSET )
	{		
	    Chain attr, type, value;
	    unsigned maxLen;
	    getAttrTypeValue(_attrList[_curRow-CUR_ROW_OFFSET], attr, type, maxLen, value);
	    
	    bool inputAccepted=false;
	    
	    if ( _vposArray[_curRow-CUR_ROW_OFFSET] + _curCol - _colOffset < maxLen )
	    {
		if ( type == Chain(INPUT_TYPE_STRING)
		     && ( isalnum (c)
			  || c == '_'
			  || c == '|'
			  || c == '-'
			  || c == '/'
			  || c == '.'
			  || c == ','
			  || c == ';'
			  || c == '*'
			  || c == '['
			  || c == ']'
			  || c == ':'
			  || c == '@'
			  || c == '='
			  || c == '!'
			  || c == '?'
			  || c == '*'
			  || c == '+'
			  || c == '#'
			  || c == '('
			  || c == ')'
			  || c == '{'
			  || c == '}'
			  || c == '['
			  || c == ']'
			  || c == '%'
			  || c == '&'
			  || c == '$'
			  || c == '>'
			  || c == '<'
			  || c == ' ' ))
		    inputAccepted=true;
		else if ( type == Chain(INPUT_TYPE_ID)
			  && ( isalnum (c)
			       || c == '_' ))
		    inputAccepted=true;
		else if ( type == Chain(INPUT_TYPE_NUMBER) && isdigit (c) )
		    inputAccepted=true;
		else if ( type == Chain(INPUT_TYPE_PWD) )
		    inputAccepted=true;
	    }
	    
	    if (  inputAccepted )
	    {		
		for ( unsigned i=VAL_MAX_LEN -1;
		      i > _vposArray[_curRow-CUR_ROW_OFFSET] + _curCol - _colOffset;
		      i--)	      		   
			_inputArray[_curRow-CUR_ROW_OFFSET][i] = _inputArray[_curRow-CUR_ROW_OFFSET][i-1];		
		
		_inputArray[_curRow-CUR_ROW_OFFSET][_vposArray[_curRow-CUR_ROW_OFFSET] + _curCol - _colOffset] = c;
				
		if (  _curCol >= _colOffset + _maxVisible ) // maxLenArray[curRow - CUR_ROW_OFFSET] )
		    _vposArray[_curRow-CUR_ROW_OFFSET]++;
		else
		    _curCol++;	     	
	    }
	}
	break;
    }
    }   
    _pNext = this;
}

ListT<Chain> Screen::Form::getValues()
{
    // store values in valList

    ListT<Chain> valList;
    
    for(unsigned i = 0; i < (unsigned)_attrList.Size(); ++i)
    {
	Chain attr, type, value;
	unsigned maxLen;
	getAttrTypeValue(_attrList[i], attr, type, maxLen, value);
	
	if ( type == Chain(INPUT_TYPE_MENU))
	{
	    Chain menuValue;
	    getListValue(value, Chain(_inputArray[i]), menuValue);
	    valList.Insert(menuValue);
	}
	else
	{
	    if ( _inputArray[i][0] )
		valList.Insert(Chain(_inputArray[i]).cutTrailing(" "));
	    else
		valList.Insert(Chain());
	}
    }

    return valList;
}

void Screen::Form::prevCursorPos(unsigned attrListSize, unsigned colOffset, unsigned curRow, unsigned curCol, unsigned& prevCurRow, unsigned& prevCurCol) 
{ 
    unsigned okRow = attrListSize + CUR_ROW_OFFSET + 1; 
    unsigned okCol = OK_COL_POS; 
    
    unsigned abortRow = attrListSize + CUR_ROW_OFFSET + 1; 
    unsigned abortCol = ABORT_COL_POS; 
    
    if ( curRow == CUR_ROW_OFFSET ) 
    { 
        prevCurRow = abortRow; 
        prevCurCol = abortCol; 
    } 
    else if ( curRow == okRow && curCol == okCol ) 
    { 
        prevCurRow = attrListSize + CUR_ROW_OFFSET - 1; 
        prevCurCol = colOffset; 
    } 
    else if ( curRow == abortRow && curCol == abortCol ) 
    { 
        prevCurRow = okRow; 
        prevCurCol = okCol; 
    } 
    else 
    { 
        prevCurRow = curRow-1; 
        prevCurCol = colOffset; 
    } 
} 

void Screen::Form::nextCursorPos(unsigned attrListSize, unsigned colOffset, unsigned curRow, unsigned curCol, unsigned& nextCurRow, unsigned& nextCurCol, unsigned navMode) 
{ 
    unsigned okRow = attrListSize + CUR_ROW_OFFSET + 1; 
    unsigned okCol = OK_COL_POS; 
    
    unsigned abortRow = attrListSize + CUR_ROW_OFFSET + 1; 
    unsigned abortCol = ABORT_COL_POS; 

    if ( curRow == attrListSize + CUR_ROW_OFFSET - 1) 
    { 
        nextCurRow = okRow; 
        nextCurCol = okCol; 
    } 
    else if ( curRow == okRow && curCol == okCol ) 
    { 
        nextCurRow = abortRow; 
        nextCurCol = abortCol; 
    } 
    else if ( curRow == abortRow && curCol == abortCol ) 
    { 
        nextCurRow = CUR_ROW_OFFSET; 
        nextCurCol = colOffset; 
    } 
    else if ( navMode == 0 )
    { 
        nextCurRow = curRow+1; 
        nextCurCol=colOffset; 
    }
    else
    {
        nextCurRow = okRow; 
        nextCurCol = okCol; 	
    }
} 

WINDOW* Screen::Form::getWindow()
{
    return _formwin;
}

Screen::Panel* Screen::Form::setError(const Chain& title, const Chain& msg)
{
    _pError->setInfo(title, msg);
    return _pError;
}

Screen::Panel* Screen::Form::FormSelect::onSelect(unsigned selected)
{  
    Chain item = getItem(selected-1);
    
    Chain key, value;
    getKeyValue(item, key, value);
    
    for(unsigned j = 0; j < (unsigned)key.length(); j++)
	_pInput[j]=key[j];
    for(unsigned j = (unsigned)key.length(); j < VAL_MAX_LEN; j++)
	_pInput[j]=0;
    
    return _pParent;
}


///////////////////////////////
// Screen::Attribute methods //
///////////////////////////////

Screen::Attribute::Attribute(Screen::Panel *pParent, Layout layout) : Panel(pParent)
{
    _layout = layout;
    for ( unsigned i=0; i < MAX_ATTR_WIN; i++)
        _attrwin[i]=0;
    _visibleIdx=0;
}

Screen::Attribute::~Attribute()
{
    for ( unsigned i=0; i < MAX_ATTR_WIN; i++)
	if ( _attrwin[i] != 0 )
	    delwin(_attrwin[i]);
}

void Screen::Attribute::setAttrList(const ListT<Chain>& titleList, const ListT< ListT<Chain> >& attrList)
{
    _titleList = titleList;
    _attrList = attrList;
}

void Screen::Attribute::show(bool doRec)
{
    // we show recursive in any case to cleanup windows for OVERLAY layout
    _pParent->show(true);
    
    unsigned xpos=1;
    unsigned ypos=2;
    
    if ( _attrList.Size() == 0 )
	return;
    
    if ( _layout == OVERLAY )
    {
	unsigned widx=_visibleIdx;
	
	if ( _attrwin[widx] != 0 )
	{
	    wclear(_attrwin[widx]);
	    delwin(_attrwin[widx]);
	}
	
	_attrwin[widx] = createWindow(xpos, ypos, _titleList[widx], &_attrList[widx]);
	
	wrefresh(_attrwin[widx]);
	wrefresh(stdscr);
	
    }
    else
    {
	unsigned widx=0;
	ListT<Chain> *pKVL = _attrList.First();
	while ( pKVL )
	{
	    _attrwin[widx] = createWindow(xpos, ypos, _titleList[widx], pKVL);
	    	    
	    unsigned maxKeyLen=0;
	    unsigned maxValLen=0;
	    Chain *pKV = pKVL->First();
	    while ( pKV )
	    {
		Chain key, value;
		
		Tokenizer t(*pKV, Chain(VALSEPTOKEN));
		t.nextToken(key);
		t.nextToken(value);
		
		if ( (unsigned)key.length() > maxKeyLen )
		    maxKeyLen = key.length();
		if ( (unsigned)value.length() > maxValLen )
		    maxValLen = value.length();
		pKV = pKVL->Next();
	    }
	    
	    
	    if ( _layout == VERTICAL )
		ypos += pKVL->Size() + 2;
	    else
		xpos += maxKeyLen + maxValLen + 3;
	    
	    
	    wrefresh(_attrwin[widx]);
	    wrefresh(stdscr);
	    
	    widx++;
	    pKVL = _attrList.Next();
	}
    }
}

WINDOW* Screen::Attribute::createWindow(unsigned xpos, unsigned ypos, const Chain& title, ListT<Chain> *pAttrList)
{
    
    WINDOW* attrwin;
    
    unsigned maxKeyLen=0;
    unsigned maxValLen=0;
    Chain *pKV = pAttrList->First();
    while ( pKV )
    {
	Chain key, value;
	
	Tokenizer t(*pKV, Chain(VALSEPTOKEN));
	t.nextToken(key);
	t.nextToken(value);
	
	if ( (unsigned)key.length() > maxKeyLen )
	    maxKeyLen = key.length();
	if ( (unsigned)value.length() > maxValLen )
	    maxValLen = value.length();
	pKV = pAttrList->Next();
    }
    
    attrwin = newwin(pAttrList->Size() + 2, maxKeyLen + maxValLen + 3, ypos, xpos);
    
    wclear(attrwin);
    
    noecho();
    keypad(attrwin, TRUE);
    
    box(attrwin, 0, 0);
    
    wcolor_set(attrwin, COL_TITLE, NULL);
    wattron(attrwin, A_BOLD);
    
    mvwprintw(attrwin, 0, 2, "%s", (char*)title);
    
    unsigned rowno=1;
    pKV = pAttrList->First();
    while ( pKV )
    {
	Chain key, value;
	
	Tokenizer t(*pKV, Chain(VALSEPTOKEN));
	t.nextToken(key);
	t.nextToken(value);
	
	unsigned colno=2;
	
	wcolor_set(attrwin, COL_TITLE, NULL);
	mvwprintw(attrwin, rowno, colno, "%s", (char*)key);
	
	colno += maxKeyLen;
	
	wcolor_set(attrwin, COL_CONTENT, NULL);
	mvwprintw(attrwin, rowno, colno, "%s", (char*)value);
	
	rowno++;
	pKV = pAttrList->Next();
    }
    
    return attrwin;
}

void Screen::Attribute::handleKey(unsigned c)
{
    switch(c)
    {
    case KEY_RETURN:
    case KEY_ESC:
    {	
	for ( unsigned i=0; i < MAX_ATTR_WIN; i++)
	{
	    if ( _attrwin[i] != 0 )
	    {
		delwin(_attrwin[i]);
		_attrwin[i]=0;
	    }
	}
	
	_visibleIdx=0;
	
	_pNext = _pParent;
	return;
    }
    case KEY_LEFT:
    {
	if ( _visibleIdx > 0 )
	    _visibleIdx--;
	else
	    _visibleIdx = _attrList.Size() -1;
	break;
    }
    case KEY_RIGHT:
    {
	if ( _visibleIdx >= _attrList.Size() -1 )
	    _visibleIdx = 0;
	else
	    _visibleIdx++;
	break;
    }
    case KEY_RESIZE:
    {
	
	for ( unsigned i=0; i < MAX_ATTR_WIN; i++)
	{
	    if ( _attrwin[i] != 0 )
	    {
		delwin(_attrwin[i]);
		_attrwin[i]=0;
	    }
	}
	
	_pParent->handleKey(c);
	break;
    }
    default:
    {	
	_pNext = onKey(c);
	return;
    }
    
    }
    _pNext = this;
}

WINDOW* Screen::Attribute::getWindow()
{
    return stdscr;
}


////////////////////
// Screen methods //
////////////////////

Screen::Screen() : SigHandler() 
{ 
    /*  Initialize ncurses  */ 
    initscr();
    curs_set(0); 
    start_color(); 

    init_pair(COL_HEADER_PASSIVE,  COLOR_WHITE,     COLOR_BLACK); 
    init_pair(COL_HEADER_ACTIVE,  COLOR_YELLOW,     COLOR_BLACK); 
    init_pair(COL_TITLE,  COLOR_YELLOW,     COLOR_BLACK); 
    init_pair(COL_CONTENT,  COLOR_YELLOW,     COLOR_BLACK);
    init_pair(COL_SELECTED,  COLOR_GREEN,     COLOR_BLACK);

    init_pair(COL_INPUT,  COLOR_GREEN,  COLOR_BLACK);

    init_pair(COL_BLUE,  COLOR_BLUE,     COLOR_BLACK);
    init_pair(COL_RED,  COLOR_RED,     COLOR_BLACK);
    init_pair(COL_YELLOW,  COLOR_YELLOW,     COLOR_BLACK);
    init_pair(COL_GREEN,  COLOR_GREEN,     COLOR_BLACK); 
    
    noecho();                  /*  Turn off key echoing                 */ 
    keypad(stdscr, TRUE);
    
    timeout(0); 

    init();

    _statusLine=Chain();
    _statusOffset=0;
    _timeout=DEFAULT_TIMEOUT;
    
    install(SIGWINCH); 
    
    _pPanel = 0;	
} 

Screen::~Screen() 
{
    curs_set(1); 
    delwin(stdscr); 
    clear();    
    endwin();	
    initscr();
    refresh();    
} 

void Screen::setTimeout(unsigned timeout)
{
    _timeout = timeout;
}

void Screen::sigCatch(int sig) 
{ 
    try 
    {		
        clear();	
	endwin();	
	initscr();
	refresh();

	install(SIGWINCH);
	
    } 
    catch ( Exception e) 
    { 
        Chain msg; 
        e.pop(msg); 
        cout << msg << endl; 
    }
}

void Screen::regShortCut(char c, unsigned code) 
{ 
    _scList.Insert(ShortCut(c, code)); 
}

void Screen::setRoot(Screen::Panel *pPanel) 
{ 
    _pPanel = pPanel;
}

void Screen::showScreen() 
{   
    bool doEnter=true;
    bool doReload=false;
    bool doRec=false;
    bool doRefresh=true;
    
    while ( _pPanel )
    {
	if ( doEnter )
	{
	    _pPanel->enter();
	}	
	
	if ( doReload )
	{
	    _pPanel->refresh();
	}

	refreshStatus();

	if ( doRefresh || _pPanel->doRefresh() )
	    _pPanel->show(doRec);

	doReload=false;
	doEnter=false;      
	doRec=false;
	
	// int colno=LEFTOFFSET; 
	attroff(A_REVERSE); 
	
	WINDOW* pWin = _pPanel->getWindow();
	if ( pWin == 0 )
	  pWin = stdscr;
	
	wtimeout(pWin, _timeout);
	int c = wgetch(pWin); 

	if ( c == ERR )
	{
	    doReload=true;
	    doRefresh=false;
	}
	else
	{
	    doRefresh=true;
	    
	    if ( c == KEY_RESIZE )
	    {
		doRec=true;
	    }
	    _pPanel->handleKey(c);

	    // if switch to new panel, we make an immediate refresh
	    if ( _pPanel != _pPanel->nextPanel() )
	    {
		doEnter=true;
		doReload=true;
	    }
	    _pPanel = _pPanel->nextPanel();
	}
    }
}

static void refreshStatus()
{    
    if ( (char*)_statusLine )
    {
	int mainy = 0, mainx = 0;   
	getmaxyx(stdscr, mainy, mainx);
	mvwprintw(stdscr, mainy-1, 0, "%s", (char*)_statusLine);
	for ( unsigned i = (unsigned)_statusLine.length(); i < mainx; i++ )
	    mvwprintw(stdscr, mainy-1, i, "%s", (char*)" ");
	wrefresh(stdscr);
    }
}

static void getKeyValue(const Chain& s, Chain& key, Chain& value)
{
    Tokenizer t(s, Chain(VALSEPTOKEN));
    Chain v;
    t.nextToken(key);
    t.nextToken(value);
}

static void calcOffset(WINDOW* parent, unsigned& starty, unsigned& startx, unsigned fraction)
{
    int xoff,yoff;
    getbegyx(parent, yoff, xoff);
    
    int x = 0, y = 0;
    getmaxyx(parent, y, x);

    if ( yoff >= 0 && xoff >= 0 && y >= 0 && x >= 0 )
    {
	startx = xoff + (x / fraction);
	starty = yoff + (y / fraction);
    }
}

