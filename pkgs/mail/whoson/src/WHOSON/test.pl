# Before `make install' is performed this script should be runnable with
# `make test'. After `make install' it should work as `perl test.pl'

######################### We start with some black magic to print on failure.

# Change 1..1 below to 1..last_test_to_print .
# (It may become useful if the test is moved to ./t subdirectory.)

BEGIN { $| = 1; print "1..6\n"; }
END {print "not ok 1\n" unless $loaded;}
use WHOSON;
$loaded = 1;
print "ok 1\n";

######################### End of black magic.

# Insert your test code below (better if it prints "ok 13"
# (correspondingly "not ok 13") depending on the success of chunk 13
# of the test code):

$ver=wso_version;
print $ver,"\n";
print "ok 2\n";

($rc,$data)=wso_login("abc","def");
print "login abc def rc=$rc, data=\"$data\"\n";
print "ok 3\n";

($rc,$data)=wso_query("abc");
print "query abc rc=$rc, data=\"$data\"\n";
print "ok 4\n";

($rc,$data)=wso_logout("abc");
print "logout abc rc=$rc, data=\"$data\"\n";
print "ok 5\n";

($rc,$data)=wso_query("abc");
print "query abc rc=$rc, data=\"$data\"\n";
print "ok 6\n";
