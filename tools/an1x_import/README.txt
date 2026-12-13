AN1x bank importer: HISTORY. In 0.3.75 the WCOG AN1x banks were built into the program (708 presets); in 0.3.76 the same translation was
written again in C++ (Source/AnalogImport.h, IMPORT... on the synth page); in 0.3.77 the built-in WCOG banks were taken out, so the banks are
now only imported by the user. The scripts and tables below are kept for reference; nothing here is part of the build.

  archive_0.3.76/AnalogImportData.inc    the 708 built-in presets (kVaImportBanks, kVaImportDefs) as they were in 0.3.75 / 0.3.76
  archive_0.3.76/AnalogImportGains.inc   their loudness gains
  an1x_parse.py   reads the .syx voice dumps (1953-byte messages)
  an1x_map.py     the Python version of the mapper: maps every voice to the analog engine's "key=value" presets (the C++ port reproduces it for
                  wc_olo_garb_an1x_A-F.syx: 124 of 124 presets, same gains; over all 14 files 1418 of 1430, the rest were over-simplified by the old repair loop)
  relax.json      repair levels per voice ("file|slot" -> 1..4): voices that rendered silent or very quiet are simplified step by step
  relax_step.py, rebuild_gain.ps1   the old repair loop; it needs the 0.3.76 tables back in Source and the --va-gain-gen-import flag, which is gone

The scripts have the old scratchpad paths: SYSDIR in an1x_parse.py, SRC in an1x_map.py, and the project path in rebuild_gain.ps1.
