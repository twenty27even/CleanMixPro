CLEANMIX PRO - INSTALLATION (Windows 10/11, 64-bit, FL Studio)
================================================================

1. Extract this whole ZIP to any folder (right-click > Extract All).
   Do NOT run INSTALL.bat from inside the ZIP.
2. Close FL Studio.
3. Double-click INSTALL.bat. Click "Yes" when Windows asks for permission.
4. Wait for the green "SUCCESS" message.
5. Open FL Studio, then rescan plugins:
     Options > Manage plugins > "Find installed plugins"
   (If the list does not show the folder C:\Program Files\Common Files\VST3,
    add it under "Plugin search paths" and rescan.)
6. Add it as an effect: in the Mixer, click an empty insert slot and choose
   CLEANMIX PRO (it is listed under VST3 / Effects).

Where things go
  Plugin:            C:\Program Files\Common Files\VST3\CLEANMIX PRO.vst3
  Old-version backup: %LOCALAPPDATA%\CLEANMIX PRO\Backup\<date-time>
  Your settings:      %APPDATA%\CLEANMIX PRO   (never touched by the installer)

Updating: just run INSTALL.bat again with the new ZIP. The old version is backed up first.
Uninstalling: double-click UNINSTALL.bat.

If something goes wrong
  * "Access denied / could not write": close FL Studio completely and run INSTALL.bat again.
  * Plugin not in FL Studio's list: rescan (step 5). Make sure the plugin list is not filtered
    to "VST2"; CLEANMIX PRO is VST3 only.
  * Windows SmartScreen / antivirus warning: the plugin is not code-signed (signing costs money),
    so Windows may show "unknown publisher". Choose "More info > Run anyway".
