{*

/**
  * login_form.tpl
  *
  * Template for login page controls added by the Multilogin plugin
  *
  * The following variables are available in this template:
  *
  * array   $select_options                       A list of the server names
  *                                               to be used as server selection
  *                                               options (values and text both)
  * string  $default_option                       The option that should be selected
  * boolean $show_remember_login_server_checkbox  Indicates if checkbox should be shown
  * boolean $login_server_checkbox_checked        Indicates if checkbox should be 
  *                                               checked by default or not (only
  *                                               relevant if checkbox is shown
  *                                               in the first place)
  *
  * Copyright (c) 2003-2008 Paul Lesniewski <paul@squirrelmail.org>,
  * Licensed under the GNU GPL. For full terms see the file COPYING.
  *
  * @package plugins
  * @subpackage multilogin
  *
  */

*}

<tr>
   <td colspan="2">
      <br />
      <center>
      <table width="350">
         <tr>
            <td bgcolor="#dcdcdc">
               <table width="100%">
                  <tr>
{* FIXME: Test i18n in Smarty; we might also try the post-processing syntax instad of gettext and php embedded here *}
                     <td width='30%' align="right">{php} echo _("Log in to"); {/php}:</td>
                     <td width="*" align="left">
                        <select name="loginServer">
                           {foreach from=$select_options item=option}<option value="{$option}"{if ($option == $default_option)} selected{/if}>{$option}</option>{/foreach}
                        </select>
                     </td>
                  </tr>
               </table>
            </td>
         </tr>
         {if $show_remember_login_server_checkbox}
         <tr>
            <td>
               <center>
{* FIXME: Test i18n in Smarty; we might also try the post-processing syntax instad of gettext and php embedded here *}
               <input type='checkbox' {if $login_server_checkbox_checked} checked{/if} name='rememberLoginServer' id='remember' value='1'><label for='remember'>{php} echo _("Remember login server"); {/php}</label>
               </center>
            </td>
         </tr>
         {/if}
      </table>
      </center>
   </td>
</tr>

