<?php

/**
  * SquirrelMail Login Manager Plugin
  * Copyright (c) 2002-2009 Paul Lesniewski <paul@squirrelmail.org>
  * Copyright (c) 2001 Ryan Orth <snubber-sm@seahat.com>
  * Licensed under the GNU GPL. For full terms see the file COPYING.
  *
  * @package plugins
  * @subpackage vlogin
  *
  */


/** 
  * Get Per-User Config Overrides
  *
  * Looks up a user in the per-user config file and, if found,
  * grabs and uses the user's custom settings.
  *
  * @param string $user The username for which to look for custom settings.
  * @param array $args The array of arguments passed to the current hook.
  *
  */
function perUserOverride_do($user, $args) 
{

   // we assume this function is called from a place 
   // where the config file has already been included...
   //
   global $at, $atConversion, $perUserSettingsFile, $useSessionBased,
          $plugins, $squirrelmail_plugin_hooks, $default_org_logo;


   // convert "at" sign...
   //
   foreach ($atConversion as $otherAt)
      $user = str_replace($otherAt, $at, $user);


   // override per-user settings
   //
   if (!empty($perUserSettingsFile) && !empty($user)) {


      // find settings for user
      //
      $userSettings = array();


      // did we already get user settings and put them in the session?
      //
      if (sqGetGlobalVar('per_user_config_override_username', $stored_user, SQ_SESSION)
       && $stored_user == $user
       && sqGetGlobalVar('per_user_config_override', $userSettings, SQ_SESSION))
      {
         // no-op
      }
         

      // otherwise, parse them out of the file
      //
      else if ($USERSETTINGS = @fopen($perUserSettingsFile, 'r'))
      {

         while (!feof($USERSETTINGS))
         {

            $line = fgets($USERSETTINGS, 4096);
            $line = trim($line);


            // skip blank lines and comment lines and php
            // open/close tag lines 
            //
            if (strpos($line, '#') === 0 || strlen($line) < 3 
             || strpos($line, '<?php') === 0 || strpos($line, '*/ ?>') === 0)
               continue;


            // parse fields out
            //
            if (substr($line, strlen($line) - 1) != ',') $line .= ',';
            preg_match_all('/(.+?),\s*/', $line, $configSettings, PREG_PATTERN_ORDER);


            // stop when we have the right username (case insensitive)
            //
            if (strtoupper($user) == strtoupper($configSettings[1][0]))
            {
               $userSettings = $configSettings[1];
               break;
            }


            // if wildcard match for user is found, 
            // grab settings, but don't stop looking 
            // for exact match
            //
            if (strpos($configSettings[1][0], '*') !== FALSE
             || strpos($configSettings[1][0], '?') !== FALSE)
            {
               if (preg_match('/^' . str_replace(array('?', '*'), array('\w{1}', '.*?'), 
                           strtoupper($configSettings[1][0])) . '$/', strtoupper($user)))
                  $userSettings = $configSettings[1];
            }

         }

         fclose($USERSETTINGS);
         sqsession_register($userSettings, 'per_user_config_override');
         sqsession_register($user, 'per_user_config_override_username');

      }

      if (sizeof($userSettings) > 0)
      {


        // put arrays of values back together
        //
        for ($x = 0; $x < sizeof($userSettings); $x++)
        {
           if (substr($userSettings[$x], 0, 1) == ',')
           {
              $userSettings[$x - 1] .= $userSettings[$x];
              array_splice($userSettings, $x, 1);
              $x--;
           }
        }


        if ($useSessionBased)
        {
           global $config_override;
           sqsession_unregister('config_override');
           // If we don't initialize this, it will work
           // together with the multilogin plugin and 
           // any settings already made for the domain
           // $config_override = array();
        }


        $already_enabled = array();


        // loop through user's settings 
        //
        foreach ($userSettings as $setting)
        {

           if (!strpos($setting, '='))
              continue;

           $matches = explode('=', $setting);


           // convert strings "true" and "false" to real boolean values
           //
           if (strtoupper($matches[1]) === 'TRUE') $matches[1] = TRUE;
           else if (strtoupper($matches[1]) === 'FALSE') $matches[1] = FALSE;


           if ($useSessionBased)
           {
              if (stristr($matches[0], 'enable_plugins') || stristr($setting, 'disable_plugins'))
                 $config_override[$matches[0]] = explode(',', $matches[1]);

              // use default org logo if configured and this org_logo non-existent
              else if (!empty($default_org_logo) && $matches[0] == 'org_logo' && !file_exists($matches[1]))
                 $config_override[$matches[0]] = $default_org_logo;

              else
                 $config_override[$matches[0]] = $matches[1];
           }
           else
           {

              // in order to set the org_title, in the browser
              // title bar, have to do it now (using an eval
              // otherwise things like $_SESSION will never be
              // found when the variable is first defined)
              //
// TODO: what about the embedded PHP setting here???
              if ($matches[0] == 'org_title')
              {
                 global $$matches[0];
                 eval('$$matches[0] = ' . $matches[1] . ';');
              }


              // use default org logo if configured and this org_logo non-existent
              //
              else if (!empty($default_org_logo) && $matches[0] == 'org_logo' && !file_exists($matches[1]))
              {
                 global $$matches[0];
                 $$matches[0] = $default_org_logo;
              }


              // enable additional plugins
              //
              else if (stristr($matches[0], 'enable_plugins'))
              {
                 $values = explode(',', $matches[1]);
                 $already_enabled = $values;
                 foreach ($values as $pluginName)
                 {
                    // function is found in Compatibility plugin v2.0.5+
                    //
                    add_plugin($pluginName, $args);
                 }
              }


              // disable plugins
              //
              else if (stristr($setting, 'disable_plugins'))
              {
                 $values = explode(',', $matches[1]);

                 // disable ALL plugins?
                 //
                 if (in_array('*', $values))
                 {
                    $reenable_vlogin = FALSE;
                    $reenable_multilogin = FALSE;
                    if (in_array('vlogin', $plugins))
                       $reenable_vlogin = TRUE;
                    if (in_array('multilogin', $plugins))
                       $reenable_multilogin = TRUE;

                    $plugins = array();
                    $squirrelmail_plugin_hooks = array();

                    // if we had already enabled some plugins,
                    // reenable them again
                    //
                    foreach ($already_enabled as $pluginName)
                       add_plugin($pluginName, $args, TRUE);

                    if ($reenable_multilogin)
                       add_plugin('multilogin', $args, TRUE);
                    if ($reenable_vlogin)
                       add_plugin('vlogin', $args, TRUE);
                 }

                 // no, just disable some plugins...
                 //
                 else
                 {
                    foreach ($values as $pluginName)
                    {
                       // function is found in Compatibility plugin v2.0.5+
                       //
                       remove_plugin($pluginName);
                    }
                 }
              }


              // regular config setting...
              //
              else
              {
                 global $$matches[0];
                 $$matches[0] = $matches[1];
              }

           }

        }


        if ($useSessionBased)
        {
      
           sqsession_register($config_override, 'config_override');
      
           include_once (SM_PATH . 'plugins/multilogin/functions.php');

           multilogin_sqoverride_config_do($args);

        }

     }

  }

}



