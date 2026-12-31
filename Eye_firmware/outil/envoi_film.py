"""Send a film to the eye over USB (into its PSRAM) and play it (test firmware of the film player).

  python outil/envoi_film.py COM4 eclats.film [--joue 6] [--libre 6]

The eye must run the film test variant (built with -DFILM_ESSAI). Opening the
port restarts the eye: the script waits, sends "film charge <bytes>", waits for
"FILM PRET", sends the file, then plays it and prints the FILM result lines.
"""

import argparse
import os
import time

import serial


def lines_until(link, marker, wait):
    data, end = b"", time.time() + wait
    while time.time() < end:
        data += link.read(1024)
        if marker.encode() in data:
            data += link.read(1024)
            break
    return data.decode("utf-8", "replace")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("port")
    parser.add_argument("film")
    parser.add_argument("--joue", type=int, default=6, help="seconds at the film's own pace (0: no)")
    parser.add_argument("--libre", type=int, default=6, help="seconds as fast as possible (0: no)")
    args = parser.parse_args()
    data = open(args.film, "rb").read()
    with serial.Serial(args.port, 115200, timeout=0.2, write_timeout=30) as link:
        time.sleep(3)  # opening the port restarts the eye
        link.reset_input_buffer()
        link.write(f"film charge {len(data)}\n".encode())
        answer = lines_until(link, "FILM PRET", 5)
        if "FILM PRET" not in answer:
            raise SystemExit("the eye did not answer FILM PRET:\n" + answer)
        start = time.time()
        for k in range(0, len(data), 4096):
            link.write(data[k:k + 4096])
            ack, end = b"", time.time() + 5
            while b"+" not in ack and time.time() < end:  # the eye acknowledges each 4 KB block
                ack += link.read(1)
            if b"+" not in ack:
                raise SystemExit(f"no acknowledgement after {k + 4096} bytes")
        answer = lines_until(link, "FILM ", 20)
        seconds = time.time() - start
        print(f"envoi : {len(data)} octets en {seconds:.1f} s ({len(data) / 1024 / seconds:.0f} Ko/s)")
        print([l for l in answer.splitlines() if l.startswith("FILM")])
        for mode, duration in (("joue", args.joue), ("libre", args.libre)):
            if duration:
                link.reset_input_buffer()
                link.write(f"film {mode} {duration}\n".encode())
                answer = lines_until(link, "FILM images=", duration + 10)
                print(mode, [l for l in answer.splitlines() if l.startswith("FILM")])
    print(os.path.basename(args.film), "joué")


if __name__ == "__main__":
    main()
