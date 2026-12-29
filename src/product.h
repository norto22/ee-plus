/* product.h - every name EE+ shows, writes or looks for, once.
   The C code includes this file; Setup, the PowerShell scripts, the .bat starters, the settings file and
   README.txt hold @NAME@ (Setup: ${NAME}) and are filled in from it by src/product.py, which the Python tools
   use too. To rename the product, change the values here and the file names that carry them. */
#ifndef EEP_PRODUCT_H
#define EEP_PRODUCT_H

#define EEP_W2(s) L##s
#define EEP_W(s) EEP_W2(s)              /* a name as a wide string */

/* What people read */
#define EEP_TITLE                   "EE+"                          /* the full name: window titles, Windows Settings > Apps */
#define EEP_NAME                    "EE+"                          /* the name inside a sentence */
#define EEP_NAME_CAPS               "EE+"                          /* the name in small gold capitals on the game's own screens */
#define EEP_SHORT                   "EE+"                          /* log lines and the graphics driver's description */
#define EEP_EDITIONS                "Steam / GOG"  /* the copies of the game that are not NeoEE's, on the launcher's and Setup's lists */
#define EEP_EDITION_STEAM           "Steam"                        /* Steam's copy (its folder is inside "steamapps"); also its name in the registry */
#define EEP_EDITION_GOG             "GOG / CD"                     /* any other copy that is not NeoEE's */
#define EEP_WORDMARK                "P L U S"                      /* the line under EMPIRE EARTH in the launcher */
#define EEP_RENDERER_NAME           "EE+ Renderer"                 /* as the game lists it; also the registry's "Rasterizer Name" */

/* Files and folders on the player's PC */
#define EEP_FILE_NAME               "EE Plus"                      /* the name inside a file name: "EE Plus Launcher.exe" */
#define EEP_SHORTCUT                "EE Plus"                      /* the desktop and Start menu shortcut */
#define EEP_LAUNCHER_EXE            "EE Plus Launcher.exe"
#define EEP_DLL                     "EEPlusDisplay.dll"            /* the renderer plugin (also in eeplus_renderer.def) */
#define EEP_ID                      "eeplus"                       /* the name inside technical file names */
#define EEP_FILE_PREFIX             "eeplus_"                      /* scripts, debug switches and dumps */
#define EEP_INI                     "eeplus_renderer.ini"
#define EEP_DEFAULT_INI             "eeplus_renderer.default.ini"
#define EEP_LOG                     "eeplus_renderer.log"
#define EEP_DIR                     "EEPlus"                       /* the mod's data folder in the game folder */
#define EEP_BACKUP_DIR              "EEPlus-backup"                /* the player's original files */
#define EEP_TOOLS_DIR               "EE-Plus"                      /* the maintenance scripts and the uninstaller */
#define EEP_TMP_NEW                 ".eep-new"                     /* half-written files */
#define EEP_TMP_OLD                 ".eep-old"

/* Textures inside the game's data. The game keeps these names in fixed-length fields: never longer than five
   letters (EEP_TEX_PREFIX) or seven (EEP_TEX_WIDE_PREFIX). Not "eep_": the game's own "sheep_..." ends in it,
   and the launcher's repair check looks for the prefix (repair.inc). */
#define EEP_TEX_STEM                "eepl"                         /* before a screen size: eepl1920x1080_ */
#define EEP_TEX_PREFIX              "eepl_"
#define EEP_TEX_WIDE_PREFIX         "eeplw_"                       /* ultrawide backgrounds */
#define EEP_HD_EXT                  ".eept"                        /* the sharp button pictures in EEPlus\hd */

/* Fonts (the family names inside the .ttf files) */
#define EEP_FONT_TITLE              "EE Plus Title"
#define EEP_FONT_UI                 "EE Plus UI"
#define EEP_FONT_REPORT_TITLE       "EE Plus Report Title"
#define EEP_FONT_REPORT_LABEL       "EE Plus Report Label"
#define EEP_FONT_REPORT_TITLE_FILE  "EEPlusReportTitle.ttf"
#define EEP_FONT_REPORT_LABEL_FILE  "EEPlusReportLabel.ttf"

/* Windows and the network */
#define EEP_REG_KEY                 "Software\\EE Plus"            /* under HKEY_CURRENT_USER */
#define EEP_UNINSTALL_ID            "EEPlus"                       /* under ...\CurrentVersion\Uninstall */
#define EEP_LAUNCHER_CLASS          "EEPlusLauncher"
#define EEP_WINDOW_CLASS            "EEPlusNotice"
#define EEP_MANIFEST_ID             "EEPlus.Launcher"
#define EEP_SLUG                    "EE-Plus"                      /* the renderer's user agent */
#define EEP_LAUNCHER_AGENT          "EE-Plus-Launcher/"            /* the launcher's user agent, before the version */
#define EEP_SETUP_ASSET             "EE.Plus.Setup.exe"            /* Setup in a GitHub release (GitHub writes spaces as dots) */
#define EEP_LAUNCHED_ENV            "EEP_FROM_LAUNCHER"                    /* set by the launcher for the game it starts */
#define EEP_TAG                     "eep"                          /* Discord message ids */

/* Empire Earth Re-Vision, the project EE+ comes from: Setup and the install scripts stop when they find it */
#define EEP_FOREIGN_NAME            "Empire Earth Re-Vision"
#define EEP_FOREIGN_BACKUP          "EE2K-backup"
#define EEP_FOREIGN_DLL             "EE2KDisplay.dll"
#define EEP_FOREIGN_TOOLS           "Empire-Earth-Re-Vision"
#define EEP_FOREIGN_RENDERER        "EE2K Renderer"                /* a registry name from before Re-Vision 3.0 the renderer still answers to */

#define EEP_HD_MAGIC                0x31504545u         /* "EEP1", the first four bytes of a sharp button picture */

#endif
