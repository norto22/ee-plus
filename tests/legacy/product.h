/* The names as they were in Empire Earth Re-Vision 3.10.0. Only `make verify-identical` and `make tree-check`
   use this file: with these values the new tree must give exactly what the old one gave. */
#ifndef EEP_PRODUCT_H
#define EEP_PRODUCT_H

#define EEP_W2(s) L##s
#define EEP_W(s) EEP_W2(s)              /* a name as a wide string */

/* What people read */
#define EEP_TITLE                   "Empire Earth Re-Vision"
#define EEP_NAME                    "Re-Vision"
#define EEP_NAME_CAPS               "RE-VISION"
#define EEP_SHORT                   "EE2K"
#define EEP_EDITIONS                "GOG / Gold"
#define EEP_WORDMARK                "R E - V I S I O N"
#define EEP_RENDERER_NAME           "Re-Vision Renderer"

/* Files and folders on the player's PC */
#define EEP_FILE_NAME               "Re-Vision"
#define EEP_SHORTCUT                "Empire Earth Re-Vision"
#define EEP_LAUNCHER_EXE            "Re-Vision Launcher.exe"
#define EEP_DLL                     "EE2KDisplay.dll"
#define EEP_ID                      "ee2k"
#define EEP_FILE_PREFIX             "ee2k_"
#define EEP_INI                     "ee2k_renderer.ini"
#define EEP_DEFAULT_INI             "ee2k_renderer.default.ini"
#define EEP_LOG                     "ee2k_renderer.log"
#define EEP_DIR                     "EE2K"
#define EEP_BACKUP_DIR              "EE2K-backup"
#define EEP_TOOLS_DIR               "Empire-Earth-Re-Vision"
#define EEP_TMP_NEW                 ".rv-new"
#define EEP_TMP_OLD                 ".rv-old"

/* Textures inside the game's data. The game keeps these names in fixed-length fields: never longer than five
   letters (EEP_TEX_PREFIX) or seven (EEP_TEX_WIDE_PREFIX). Not "eep_": the game's own "sheep_..." ends in it,
   and the launcher's repair check looks for the prefix (repair.inc). */
#define EEP_TEX_STEM                "ee2k"
#define EEP_TEX_PREFIX              "ee2k_"
#define EEP_TEX_WIDE_PREFIX         "ee2kuw_"
#define EEP_HD_EXT                  ".rvt"

/* Fonts (the family names inside the .ttf files) */
#define EEP_FONT_TITLE              "EE2K Title"
#define EEP_FONT_UI                 "EE2K UI"
#define EEP_FONT_REPORT_TITLE       "RV Report Title"
#define EEP_FONT_REPORT_LABEL       "RV Report Label"
#define EEP_FONT_REPORT_TITLE_FILE  "RVReportTitle.ttf"
#define EEP_FONT_REPORT_LABEL_FILE  "RVReportLabel.ttf"

/* Windows and the network */
#define EEP_REG_KEY                 "Software\\Re-Vision"
#define EEP_UNINSTALL_ID            "EmpireEarthReVision"
#define EEP_LAUNCHER_CLASS          "EERVLauncher"
#define EEP_WINDOW_CLASS            "ReVisionNotice"
#define EEP_MANIFEST_ID             "EERV.Launcher"
#define EEP_SLUG                    "Re-Vision"
#define EEP_LAUNCHER_AGENT          "Empire-Earth-Re-Vision-Launcher/"
#define EEP_SETUP_ASSET             "Re-Vision.Setup.exe"
#define EEP_LAUNCHED_ENV            "EERV_FROM_LAUNCHER"
#define EEP_TAG                     "rv"

/* Empire Earth Re-Vision, the project EE+ comes from: Setup and the install scripts stop when they find it */
#define EEP_FOREIGN_NAME            "Empire Earth Re-Vision"
#define EEP_FOREIGN_BACKUP          "EE2K-backup"
#define EEP_FOREIGN_DLL             "EE2KDisplay.dll"
#define EEP_FOREIGN_TOOLS           "Empire-Earth-Re-Vision"
#define EEP_FOREIGN_RENDERER        "EE2K Renderer"

#define EEP_HD_MAGIC                0x31545652u         /* "RVT1", the first four bytes of a sharp button picture */

#endif
