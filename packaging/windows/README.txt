mUI Studio @VERSION@ for Windows
================================

mUI Studio is a visual editor for mUI, a GUI library for microcontrollers. It
draws your screens, runs your scripts, and exports C code or a screen bundle
for your firmware.

This is the portable package. There is nothing to install, and you don't need
Qt or Visual Studio.


Start it
--------

1. Unpack the whole zip into a folder that you can write to, such as
   C:\Tools\mUI-Studio-@VERSION@-windows-x64. Don't run it from inside the zip.
2. Double-click mui-studio.exe.
3. To open the example, choose File > Open and pick examples\thermostat.muiproj.

Keep the files of the folder together. mui-studio.exe needs the DLLs and the
folders beside it, and mui_bake.exe, which Studio runs to convert fonts and
images.

To remove it, delete the folder. Studio keeps its settings in your user profile.


What you need
-------------

- Windows 10 or Windows 11, 64-bit.
- A graphics driver is not required. Studio draws in software.


If Windows says it protected your PC
------------------------------------

This download is not code-signed, so Microsoft Defender SmartScreen can show
"Windows protected your PC" with the publisher "Unknown publisher". Choose
"More info", and then "Run anyway". To avoid the message, open the Properties of
the zip before you unpack it, and select "Unblock". To check that you have the
file that was published, compare its SHA-256 with the .sha256 file on the
release page:

    certutil -hashfile mUI-Studio-@VERSION@-windows-x64.zip SHA256


Licenses and source
-------------------

mUI Studio is free software under the GNU General Public License, version 3.
It comes with no warranty. LICENSE.txt has the license.

THIRD-PARTY-NOTICES.txt names the other software in this package, and the
licenses folder has their texts. SOURCE.txt says where to get the source code of
Studio, of the mUI library, and of Qt.


More
----

Guide:   https://tannerhollis.github.io/mUI-Studio/
Source:  https://github.com/TannerHollis/mUI-Studio
Issues:  https://github.com/TannerHollis/mUI-Studio/issues
