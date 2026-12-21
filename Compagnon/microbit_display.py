"""Display-only MicroPython port. The packer includes director.py before this file."""


def paint(display, actor):
    left, right = actor.wings()
    emotion = actor.emotion
    eyelid = 3 if emotion in "TDH" or actor.napping else 2
    if emotion in "QP":
        eyelid = 1
    intensity = (9 * actor.eye() + 50) // 100
    for y in range(5):
        for x in range(5):
            side = left if x < 2 else right
            edge = x == 0 or x == 4
            if x == 2:
                value = intensity if y == eyelid else 0
                if emotion in "SE" and y in (1, 3):
                    value = 4
            elif edge and side:
                value = 6 if y in (0, 1, 2) else 0
            elif edge:
                value = 2 if y == 4 else 0
            elif side:
                value = 5 if y in (1, 3) else 0
            else:
                value = 3 if y in (2, 3, 4) else 0
            if x in (1, 3) and y == 1 and emotion in "FA":
                value = 9
            if x in (1, 3) and y == 3 and emotion in "JV":
                value = 8
            display.set_pixel(x, y, value)


def show_companion(book):
    from microbit import button_a, button_b, display, pin_logo, running_time, set_volume, sleep
    import music

    actor = Director(book)  # noqa: F821 - included by build_microbit.py
    set_volume(48)
    paused = False
    last = running_time()
    pressed = 0
    touched = False
    tone = None
    badge = 0
    while True:
        now = running_time()
        dt = min(150, (now - last) & 0x3FFFFFFF)
        last = now
        keys = int(button_a.is_pressed()) + 2 * int(button_b.is_pressed())
        if keys:
            pressed |= keys
        elif pressed:
            if pressed == 3:
                paused = not paused
                music.stop()
                tone = None
                badge = 0
                display.clear()
            elif not paused:
                if pressed == 1:
                    badge = 0
                    actor.play(actor.choose())
                else:
                    actor.set_profile((actor.profile + 1) % len(book["profiles"]))
                    display.show(str(actor.profile + 1))
                    badge = 750
                music.stop()
                tone = None
            pressed = 0
        logo = pin_logo.is_touched()
        if logo and not touched:
            actor.configure(True, not actor.sound, True, True)
            if not actor.sound:
                tone = None
                music.stop()
        touched = logo
        if not paused:
            actor.advance(dt)
            if badge:
                badge = max(0, badge - dt)
            else:
                paint(display, actor)
            cue = actor.take_sound()
            if cue:
                tone = book["sounds"][cue]
                age = 0
            if tone:
                begin, end, length = tone
                hz = begin + (end - begin) * age // length
                music.pitch(hz, min(40, length - age), wait=False)
                age += dt
                if age >= length:
                    tone = None
        sleep(30)
