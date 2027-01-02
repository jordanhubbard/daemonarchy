<?php


   // Global Variables, don't touch these unless you want to break the plugin
   //
   global $removeDomainIfGiven, $at, $dot, $dontUseHostName,
          $vlogin_debug;



   // If users log in with a full email address, you can strip
   // off the domain information, leaving just the username.
   // The domain name parsed out of the URL by this plugin
   // will be added back to the username unless you use the
   // $dontUseHostName functionality
   //
   $removeDomainIfGiven = 1;


   // You can choose not to append the host name to users' login
   // names no matter what by setting this to 1.
   //
   $dontUseHostName = 1;


   // Some mail systems won't take the '@' symbol in the login name for virtual
   // host setups.  Change that here:
   //
   $at = '@';


   // also change the '.' symbol if necessary.
   //
   $dot = '.';


   // Turn this on to test your configuration settings - the final
   // IMAP login value will be presented after all processing has
   // been completed
   //
   $vlogin_debug = 0;


