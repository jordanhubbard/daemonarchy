#!/bin/perl --

$telfile = shift;
$mailfile = shift;

open IN, $telfile;
while(<IN>){
   chomp;
   split(/\t+/);
   ($cmd,$num,$grp,$sec,$yomi,$kanji,$tel,$mail) = @_;
   if ($cmd ne 'M') {
      print "$_\n";
   } else {
      $dbnum{sprintf("%04d",$num)} = $num;
      $dbgrp{$num} = $grp;
      $dbsec{$num} = $sec;
      $dbyomi{$num} = $yomi;
      $dbkanji{$num} = $kanji;
      $dbtel{$num} = $tel;
      $dbmail{$num} = $mail;
   }
}

open IN, $mailfile;
while(<IN>){
   chomp;
   split(/\t+/);
   ($cmd,$num,$grp,$sec,$yomi,$kanji,$tel,$mail) = @_;
   if ($cmd ne 'M' || $mail eq '???') {
   } else {
      if ($dbtel{$num}){
	 $dbmail{$num} = $mail;
      } else {
	 $dbnum{sprintf("%04d",$num)} = $num;
	 $dbgrp{$num} = $grp;
	 $dbsec{$num} = $sec;
	 $dbyomi{$num} = $yomi;
	 $dbkanji{$num} = $kanji;
	 $dbtel{$num} = $tel;
	 $dbmail{$num} = $mail;
      }
   }
}

foreach $key (sort(keys %dbnum)) {
   $num = $dbnum{$key};
   print "M\t$num\t$dbgrp{$num}\t$dbsec{$num}\t$dbyomi{$num}\t$dbkanji{$num}\t$dbtel{$num}\t$dbmail{$num}\n";
}
