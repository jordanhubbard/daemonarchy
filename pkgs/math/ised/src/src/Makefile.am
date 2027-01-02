bin_PROGRAMS = ised
ised_SOURCES = ised.cpp base.cpp base.h methods.cpp methods.h unroll.cpp unroll.h \
	shunting.cpp shunting.h tokener.cpp tokener.h vm.cpp vm.h operators.h operators-utf8.h
ised_CPPFLAGS = -DVALUE=@FLOAT_TYPE@ -DIVALUE=I@INT_TYPE@ -DTRAPOVERFLOWS=@TRAPOVERFLOWS@ -DTOGGLESYSCALL=@TOGGLESYSCALL@ -DUSE_UTF8=@USE_UTF8@
ised_CXXFLAGS = -O3 -pipe
