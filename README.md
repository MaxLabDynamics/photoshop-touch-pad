# Photoshop Touch Pad

Draw or erase directly in Photoshop with a Windows touchscreen stylus. The native x64 add-on runs inside Photoshop. Made by MaxLab Dynamics LLC.

## Install on Windows

1. Use Windows x64, Photoshop 24.2 or later, and Adobe Creative Cloud Desktop.
2. Download [Install Photoshop Touch Pad.exe](dist/Install%20Photoshop%20Touch%20Pad.exe) from this repository. On GitHub, open the file and select **Download raw file**.
3. Exit any previous Touch Pad tray helper. Double-click the installer. It includes the plugin package and uses Adobe's Unified Plugin Installer Agent.
4. Restart Photoshop. Open **Plugins > Photoshop Touch Pad > Touch Pad**, then select **Enable drawing**.

Adobe UXP Developer Tool is only needed for development. The installed plugin does not use a tray helper or a folder connection.

## Draw and adjust tracking

- Press **B** for Brush or **E** for Eraser. Touch the canvas with the stylus to start drawing.
- The mouse takes over after a pen stroke ends. If using the mouse first, allow the mouse hold interval to expire before touching down with the pen.
- The panel adjusts sensitivity, tracking response, pixel step, pen idle time, and mouse hold time.
- Use **Disable drawing** in the panel or **Ctrl+Alt+F8** to pause capture.

## Build from source

1. Install Visual Studio Build Tools with Desktop development with C++, a Windows SDK, and Adobe UXP Developer Tool. Download Adobe's [UXP Hybrid Plugin SDK](https://developer.adobe.com/uxp/guides/how-to/hybrid-plugins/) separately.
2. Extract the SDK into the repository's local `sdk` directory so `sdk/src/api` and `sdk/src/utilities` exist. The Adobe SDK is not included.
3. In `BuildNative.cmd` and `TestNative.cmd`, adjust the path to `vcvars64.bat` if your Visual Studio installation differs. Run `BuildNative.cmd` to build `plugin/win/x64/touchpad.uxpaddon`. Run `TestNative.cmd` to smoke-test startup and shutdown.
4. In UXP Developer Tool, add `plugin/manifest.json` and use **Load** for development or **Package** to create the installable CCX.
5. To rebuild the one-click installer, use Windows PowerShell from the repository root and run:

   ```powershell
   & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe '/resource:dist/com.touchpad.photoshop.local_PS.ccx,com.touchpad.photoshop.local_PS.ccx' '/out:dist/Install Photoshop Touch Pad.exe' installer/OneClickSetup.cs
   ```

   Put the newly built CCX into `dist` before running this command. Keep its filename as shown.

## Troubleshooting

If the installer cannot find Adobe's installer, check that Creative Cloud Desktop is installed. After installation, fully restart Photoshop if the panel does not appear. If the stylus produces no marks, check that the layer is editable, select Brush, and confirm the panel has enabled drawing.

## Free use and no resale

Anyone can use this plugin for free and modify or improve it for their own use. Selling the plugin or any modified version is prohibited.

This plugin is in early development. Bugs, glitches, and compatibility issues are possible. See [the license](LICENSE.md) for the warranty and liability terms.
