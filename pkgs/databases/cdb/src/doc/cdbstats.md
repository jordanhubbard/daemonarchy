### NAME

cdbstats - print statistics regarding a constant database

### SYNOPSIS

`cdbstats`

### DESCRIPTION

`cdbstats` reads a (seekable) constant database
from its standard input
and prints a few statistics:

* `records` is the number of records in the database;
* `d0` is the number of records at distance 0 from their hash;
* `d1` is the number of records at distance 1 from their hash;
* etc.

There is also a `cdb64stats` that uses cdb64 format instead of cdb format.

### SEE ALSO

**cdbget**(1),
**cdbmake**(1),
**cdbtest**(1)
