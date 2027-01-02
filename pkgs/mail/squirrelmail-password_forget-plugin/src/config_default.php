<?php

/**
  * SquirrelMail Password Forget Plugin
  * Copyright (c) 2003-2011 Paul Lesniewski <paul@squirrelmail.org>
  * Copyright (c) 2000-2001 Tyler Akins
  * Licensed under the GNU GPL. For full terms see the file COPYING.
  *
  * @package plugins
  * @subpackage password_forget
  *
  */

   global $known_clients;



   // This is a list of known client addresses
   // for which this plugin should NOT be active.
   // You may specify IP addresses or any acceptable
   // regular expression pattern.  Since this is
   // used as a regular expression pattern, normal
   // IP addresses need to be given as follows, with
   // periods escaped:
   //
   //    '127\.0\.0\.1'
   //
   // For example:
   //
   // $known_clients = array(
   //    '127\.0\.0\.1',
   //    '192\.168.*',
   // );
   //
   $known_clients = array(
   );



