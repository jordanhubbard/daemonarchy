from sqlcached_client import *
import time

sq = SQLCacheD()
sq.query("DELETE FROM cache")

count = 100000

print "Please wait..."

time1 = time.time()
for x in xrange(count):
    sq.query("INSERT INTO cache(key, value, time) VALUES('%s', '%s', '%d')" % ("key %d" % x, "value %d" % x, int(time1)))

time2 = time.time()
qps = count / (time2 - time1)

print "INSERT: %0.1f qps" % qps

time1 = time.time()
for x in xrange(count):
    sq.query("SELECT value FROM cache WHERE key='%s'" % ("key %d" % x))

time2 = time.time()
qps = count / (time2 - time1)

print "SELECT: %0.1f qps" % qps


