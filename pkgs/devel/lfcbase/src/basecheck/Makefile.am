AM_CPPFLAGS = -I../src ${MINGWDEF}

noinst_PROGRAMS = versiontest datetimetest base64test chaintest dectest timertest sleepertest getopttest getlongopttest settest filetest dirtest \
	shmtest semtest threadtest avltest treetest stacktest tokentest textindextest netserver netclient \
	listtest logtest matchtest bmtest exceptest biginttest bigdectest \
	crypttest aescrypttest cmdexetest sigtest screentest pagtest outstreamtest graphtest hashtest replacetest

TESTS = versiontest datetimetest base64test chaintest dectest timertest sleepertest getopttest getlongopttest settest filetest dirtest shmtest semtest threadtest avltest treetest stacktest tokentest textindextest listtest logtest matchtest bmtest exceptest biginttest bigdectest crypttest aescrypttest cmdexetest sigtest outstreamtest graphtest hashtest replacetest

LOG_DRIVER = env AM_TAP_AWK='$(AWK)' $(SHELL) \
                  $(top_srcdir)/build-aux/tap-driver.sh

EXTRA_DIST = $(TESTS)

clean-local:
	-rm -rf *.log *.trs logFile copyFile testFile renameFile pager.hist

aescrypttest_SOURCES = AESCryptTest.cc
aescrypttest_LDADD =  -L../src/.libs -llfcbase 

base64test_SOURCES = Base64Test.cc
base64test_LDADD =  -L../src/.libs -llfcbase 

datetimetest_SOURCES = DatetimeTest.cc
datetimetest_LDADD =  -L../src/.libs -llfcbase 

chaintest_SOURCES = ChainTest.cc
chaintest_LDADD =  -L../src/.libs -llfcbase  

dectest_SOURCES = DecTest.cc 
dectest_LDADD =  -L../src/.libs -llfcbase  

timertest_SOURCES = TimerTest.cc
timertest_LDADD =  -L../src/.libs -llfcbase   

sleepertest_SOURCES = SleeperTest.cc
sleepertest_LDADD =  -L../src/.libs -llfcbase   

getopttest_SOURCES = GetOptTest.cc 
getopttest_LDADD =  -L../src/.libs -llfcbase   

getlongopttest_SOURCES = GetLongOptTest.cc
getlongopttest_LDADD =  -L../src/.libs -llfcbase   

settest_SOURCES = SetTest.cc
settest_LDADD =  -L../src/.libs -llfcbase    

filetest_SOURCES = FileTest.cc
filetest_LDADD =  -L../src/.libs -llfcbase    

dirtest_SOURCES = DirectoryTest.cc
dirtest_LDADD =  -L../src/.libs -llfcbase    

shmtest_SOURCES = ShmTest.cc
shmtest_LDADD =  -L../src/.libs -llfcbase    

semtest_SOURCES = SemTest.cc
semtest_LDADD =  -L../src/.libs -llfcbase    

threadtest_SOURCES = ThreadTest.cc
threadtest_LDADD =  -L../src/.libs -llfcbase    

avltest_SOURCES = AVLTreeTest.cc
avltest_LDADD =  -L../src/.libs -llfcbase    

treetest_SOURCES = TreeTest.cc
treetest_LDADD =  -L../src/.libs -llfcbase    

stacktest_SOURCES = StackTest.cc 
stacktest_LDADD =  -L../src/.libs -llfcbase    

tokentest_SOURCES = TokenTest.cc
tokentest_LDADD =  -L../src/.libs -llfcbase    

textindextest_SOURCES = TextIndexTest.cc
textindextest_LDADD =  -L../src/.libs -llfcbase    

netserver_SOURCES = NetServer.cc
netserver_LDADD =  -L../src/.libs -llfcbase    

netclient_SOURCES = NetClient.cc
netclient_LDADD =  -L../src/.libs -llfcbase    

listtest_SOURCES = ListTest.cc
listtest_LDADD =  -L../src/.libs -llfcbase    

logtest_SOURCES = LogTest.cc
logtest_LDADD =  -L../src/.libs -llfcbase    

matchtest_SOURCES = MatchTest.cc
matchtest_LDADD =  -L../src/.libs -llfcbase    

bmtest_SOURCES = BitmapTest.cc
bmtest_LDADD =  -L../src/.libs -llfcbase    

exceptest_SOURCES = ExceptionTest.cc
exceptest_LDADD =  -L../src/.libs -llfcbase    

biginttest_SOURCES = BigIntTest.cc
biginttest_LDADD =  -L../src/.libs -llfcbase    

bigdectest_SOURCES = BigDecTest.cc
bigdectest_LDADD =  -L../src/.libs -llfcbase    

crypttest_SOURCES = CryptTest.cc
crypttest_LDADD =  -L../src/.libs -llfcbase    

cmdexetest_SOURCES = CmdExeTest.cc
cmdexetest_LDADD =  -L../src/.libs -llfcbase    

versiontest_SOURCES = VersionTest.cc
versiontest_LDADD =  -L../src/.libs -llfcbase

sigtest_SOURCES = SigTest.cc 
sigtest_LDADD =  -L../src/.libs -llfcbase

screentest_SOURCES = ScreenTest.cc 
screentest_LDADD =  -L../src/.libs -llfcbase

pagtest_SOURCES = PagTest.cc 
pagtest_LDADD =  -L../src/.libs -llfcbase

outstreamtest_SOURCES = OutStreamTest.cc 
outstreamtest_LDADD =  -L../src/.libs -llfcbase

graphtest_SOURCES = GraphTest.cc 
graphtest_LDADD =  -L../src/.libs -llfcbase

hashtest_SOURCES = HashTest.cc 
hashtest_LDADD =  -L../src/.libs -llfcbase

replacetest_SOURCES = ReplaceTest.cc 
replacetest_LDADD =  -L../src/.libs -llfcbase

