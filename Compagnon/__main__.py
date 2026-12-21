"""Launch a local-only desktop session, or smoke-test the packaged application."""

import os
import sys


def check():
    os.environ["QT_QPA_PLATFORM"] = "offscreen"
    import miniaudio

    from Compagnon.atelier import QApplication, PersonalityPanel

    app = QApplication([])
    panel = PersonalityPanel()
    try:
        panel.resize(1060, 724)
        panel.show()
        panel.perform(4)
        panel.step(1200)
        app.processEvents()
        if panel.grab().isNull() or panel.library.count() != 40:
            raise RuntimeError("Incomplete companion installation")
        if not panel.speaker.open([miniaudio.Backend.NULL]):
            raise RuntimeError("Missing audio library")
    finally:
        panel.close()


if __name__ == "__main__":
    if "--check" in sys.argv:
        check()
    else:
        from Compagnon.atelier import main

        main()
