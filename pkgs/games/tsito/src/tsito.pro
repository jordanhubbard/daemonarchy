# This file is for compiling xiangqi-engine for use on zaurus PDA

TEMPLATE	= app
CONFIG		= release
CXXFLAGS	+= -DBOOKDIR=\"/opt/Qtopia/share/tsito\"
HEADERS		= src/Board.h src/Command.h src/Controller.h src/Engine.h src/Evaluator.h \
		  src/HashTable.h src/Interface.h src/Lawyer.h src/Move.h src/OpeningBook.h \
		  src/Options.h src/Transposition.h src/Timer.h
SOURCES		= src/Board.cpp src/Command.cpp src/Controller.cpp src/Engine.cpp \
		  src/Evaluator.cpp src/Interface.cpp src/Lawyer.cpp src/Move.cpp \
		  src/OpeningBook.cpp src/Options.cpp src/Transposition.cpp src/Timer.cpp \
		  src/main.cpp
INCLUDEPATH	+= $(QPEDIR)/include
DEPENDPATH	+= $(QPEDIR)/include
LIBS		+= -lstdc++
TARGET		= tsito

