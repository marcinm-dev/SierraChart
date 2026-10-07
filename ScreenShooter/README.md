# ScreenShooter

A screenshot tool for Sierra Chart built from three parts that work together. `Screenshooter.cpp` is an ACSIL study (Control Bar buttons) that saves the chart image plus a small text file with the symbol, the interval and the window title. `engine.py` is a Python program that turns the raw image into a Trade Navigator style picture (header with the instrument description, tinted price and time axes, retouched price labels) and names the file. `note_shot_RESIDENT.py` is a small resident Python (tkinter) window where a screenshot number can be typed before the shot. The study and the two Python programs talk to each other through files and a shared-memory path, so all three have to be present. Windows only; Python needs Pillow (engine) and pywin32 (note window).

## Versions

Versions are git tags: `screenshooter-v3`, `screenshooter-v6`, `screenshooter-v10`, `screenshooter-v11`, `screenshooter-v12`, `screenshooter-v13`, `screenshooter-v14`, `screenshooter-v15`, `screenshooter-v16`, `screenshooter-v20`, `screenshooter-v21`, `screenshooter-v22`, `screenshooter-v23`, `screenshooter-v24`, `screenshooter-v26`, `screenshooter-v27`, `screenshooter-v28`.

- **V3**: First ACSIL study: Control Bar buttons SHOOT and SET FLD, saves the chart image and a three-line text file and starts the Python engine.
- **V6**: First Python engine: Trade Navigator style header, tinted price and time axes, symbol and contract date parser.
- **V10**: Resident Python note window, shared-memory folder bridge, event signal to the engine and screenshot ID selection.
- **V11**: Hide the crosshair while taking a screenshot.
- **V12**: Hide the Chart Tool Values window while taking a screenshot.
- **V13**: CPU optimisations, persistent shared-memory handles and automatic hiding of the study.
- **V14**: Further optimisations and simplifications of the code.
- **V15**: Refactor the engine into classes and keep it resident in RAM.
- **V16**: Read the screenshot number from the note and use it as the file name.
- **V20**: Repaired communication bridge: RAM polling (KISS) instead of events, in the study and in the engine.
- **V21**: Note window synchronised with the engine: the same RAM polling bridge in the study and in note_shot_RESIDENT.py.
- **V22**: CPU optimisations of the study.
- **V23**: Note window: error handling, singleton lock and CPU optimisations.
- **V24**: Engine: sequential screenshot number scanner and diagnostic output.
- **V26**: Engine: retouch of price labels cut off at the top and bottom of the price axis, interval detection for M1, Q1 and Y1.
- **V27**: Engine: instrument name lookup table and a deterministic header description.
- **V28**: Engine: new order of the screenshot numbers in the sequence list.

## Notes

- This history was imported from the author's own notes after the work was done. Commit dates are the dates of the saved code snapshots (US Eastern time). Every version was run by the author in Sierra Chart.
- Version numbers are the numbers of the author's work sessions ("Prompt N"), so there are gaps: sessions 1, 2, 4, 5, 7, 8, 9, 17, 18, 19 and 25 have no separate code snapshot. Their results are visible in the next saved version (the retouch of session 25 is inside V26).
- Each commit holds all files as they were at that moment; a version changes only the file(s) saved at that time. `engine.py` appears in V6 and `note_shot_RESIDENT.py` in V21, although the study already starts the note window in V10: the note program existed earlier but no snapshot of it was saved before V21.
- V3 and V6 are the first saved snapshots. V6 matches session 6 clearly. V3 (the first ACSIL snapshot, still without the note window and the RAM bridge) is the best match for session 3, but it could also come from session 4 or 5, because the ACSIL code did not change during those sessions.
- V20 and V21 each contain two files saved in the same minute.
- The engine snapshots V24, V26 and V27 carried one and the same date in the notes. They are dated 26 May 2026, one hour apart, in the order of the sessions.
- V28 is the `engine.py` file as it was saved on 7 October 2026: it differs from V27 only in the order of the screenshot numbers in the `SEQUENCES` list.
- The code is copied as it was saved, including Polish comments. The default paths in the study inputs (Python location, `TN_Engine` folder, screenshot folder) are the author's own and have to be changed to your own. The logo image used by the engine is not part of this repository.
