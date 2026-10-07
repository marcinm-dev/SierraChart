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
