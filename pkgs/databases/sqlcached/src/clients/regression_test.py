# -*- coding: utf-8 -*-

from sqlcached_client import *
from time import time

sq = SQLCacheD()
sq.query("DELETE FROM cache")

sq.query("INSERT INTO cache(key, value, time) VALUES('%s', '%s', %d)" % ("name1", "Ommadawn", time()))
sq.query("INSERT INTO cache(key, value, time) VALUES('%s', '%s', %d)" % ("name2", "Žagi", time()))

for row in sq.query("SELECT * FROM cache"):
    print row


