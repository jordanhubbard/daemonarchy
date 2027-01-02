<?php


   // Global Variables, don't touch these unless you want to break the plugin
   //
   global $strip_domain_only, $add_default_domain_only;



   // Turns on the settings needed to make sure user logins
   // have any domain stripped off of them if given.  That 
   // is, "jamie@example.net" is changed to "jamie".  
   //
   // No other Vlogin functionality is turned on unless you 
   // do so by adding your own config.php in the data 
   // directory with your desired features enabled.
   //
   $strip_domain_only = 0;


   // Turns on the settings needed to make sure that user 
   // logins always have the default SquirrelMail domain 
   // applied to them.  
   //
   // No other Vlogin functionality is turned on unless you 
   // do so by adding your own config.php in the data 
   // directory with your desired features enabled.
   //
   $add_default_domain_only = 0;


