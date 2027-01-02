<?php

/**
  * SquirrelMail Email Footer Plugin
  * Copyright (c) 2001 Ray Black III <allah@accessnode.net>,
  * Copyright (c) 2003-2009 Paul Lesniewski <paul@squirrelmail.org>,
  * Licensed under the GNU GPL. For full terms see the file COPYING.
  *
  * @package plugins
  * @subpackage email_footer
  *
  */

   global $plain_text_email_footer, $html_email_footer,
          $email_footer_debug, $email_footer_on_drafts,
          $enable_footer_configuration_in_vadmin,
          $vadmin_email_footer_enable_admin_levels,
          $vadmin_email_footer_admin_levels;



   // Specify your plain text email footer here.
   // It is a good idea to keep line length to
   // under 70 about characters and end each line
   // with a newline character ("\n").
   //
   // See the Description section in the README
   // file to learn how to specify this setting on
   // a per-domain, per-user or per-IMAP server basis
   // using the Login Manager or Multilogin plugins.
   //
   $plain_text_email_footer

= "\n\n"
. "-----------------------------------------\n"
. "This email was sent using SquirrelMail.\n"
. "   \"Webmail for nuts!\"\n"
. "http://squirrelmail.org/\n";



   // If you have the "HTML Mail" plugin installed, 
   // you may want to specify a HTML-formatted 
   // version of the footer for users who send their 
   // email in HTML.  This is OPTIONAL (the plain
   // text footer given above will be used if this
   // setting is empty),  but if you want to send a 
   // footer in HTML format, designate it here.
   // Note that each line should end with a <br /> 
   // tag instead of newline characters as above.
   //
   // See the Description section in the README
   // file to learn how to specify this setting on
   // a per-domain, per-user or per-IMAP server basis
   // using the Login Manager or Multilogin plugins.
   //
   $html_email_footer

= "<br /><br />"
. "<hr />"
. "This email was sent using <b>SquirrelMail</b>.<br />"
. "   \"Webmail for nuts!\"<br />"
. "<a href=\"http://squirrelmail.org\">http://squirrelmail.org/</a><br />";              



   // When saving a draft message, should the footer
   // be added?  1 = yes, 0 (zero) = no.
   //
   $email_footer_on_drafts = 0;



   // If you use the Vadmin plugin, you can allow Vadmin
   // administrators to set the email footer for their
   // domain.  If you enable this setting, the footers
   // in this configuration file will be ignored.
   //
   $enable_footer_configuration_in_vadmin = 0;



   // If $enable_footer_configuration_in_vadmin is enabled,
   // you can determine which Vadmin administrator types can
   // control the email footer on/off switch and which can
   // control the email footer text itself.  These must be
   // arrays and can contain "ELVIS" (superusers are allowed),
   // "CROSS" (administrators with multi-domain access are
   // allowed), and/or "LOWLY" (single-domain administrators
   // are allowed).
   //
   $vadmin_email_footer_enable_admin_levels = array(
      'ELVIS',
//      'CROSS',
//      'LOWLY',
   );
   $vadmin_email_footer_admin_levels = array(
      'ELVIS',
      'CROSS',
      'LOWLY',
   );



   // When debugging, set this to 1
   //
   $email_footer_debug = 0;



