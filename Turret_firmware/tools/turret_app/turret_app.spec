# -*- mode: python ; coding: utf-8 -*-
# PyInstaller recipe of the desktop client: one folder (or one file) that
# needs no Python on the PC.
#   pip install pyinstaller -r tools/turret_app/requirements.txt
#   pyinstaller tools/turret_app/turret_app.spec          (from Turret_firmware/)
# Result: dist/TurretApp/TurretApp.exe (Windows) or dist/TurretApp/TurretApp.
# The release workflow (.github/workflows/release.yml) builds the Windows one
# and attaches TurretApp-windows.zip to every release.
import os

from PyInstaller.utils.hooks import collect_data_files, collect_submodules

here = os.path.dirname(os.path.abspath(SPEC))
# esptool flashes the AMOLED eye (Mood tab): its flasher stubs are data files, its
# targets are imported by name.
esptool_datas = collect_data_files("esptool") + collect_data_files("esp_pylib")
esptool_imports = collect_submodules("esptool") + collect_submodules("esp_pylib")

a = Analysis(
    [os.path.join(here, "app.py")],
    pathex=[here, os.path.dirname(here)],
    binaries=[],
    datas=[(os.path.join(here, "assets"), "assets")] + esptool_datas,  # the turret pictures of the Status tab
    hiddenimports=["pyqtgraph", "PySide6.QtWidgets", "PySide6.QtGui", "PySide6.QtCore"] + esptool_imports,
    hookspath=[],
    runtime_hooks=[],
    excludes=["PySide6.QtWebEngineCore", "PySide6.QtWebEngineWidgets", "PySide6.Qt3DCore", "PySide6.QtQuick",
              "PySide6.QtQml", "PySide6.QtMultimedia", "PySide6.QtPdf", "PySide6.QtCharts", "tkinter", "matplotlib",
              "scipy", "pandas"],
    noarchive=False,
)
pyz = PYZ(a.pure)
exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name="TurretApp",
    debug=False,
    strip=False,
    upx=False,
    console=False,
)
coll = COLLECT(exe, a.binaries, a.datas, strip=False, upx=False, name="TurretApp")
