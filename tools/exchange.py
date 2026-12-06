#!/usr/bin/env python3
"""Serve one Mac folder over the GS/OS QEMU exchange socket."""

import argparse
import os
import secrets
import socket
import stat
import sys

LIMIT = 64 * 1024 * 1024


def valid_name(name):
    return (
        0 < len(name) <= 255
        and name not in (b".", b"..")
        and b"/" not in name
        and all(byte >= 32 and byte != 127 for byte in name)
    )


def send(link, header, payload=b""):
    link.sendall(header + b"\n")
    if payload:
        link.sendall(payload)


def receive_file(link, directory, name, source, length):
    temporary = b".gsos-" + secrets.token_hex(12).encode()
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600,
                 dir_fd=directory)
    try:
        with os.fdopen(fd, "wb") as target:
            send(link, b"OK")
            remaining = length
            write_error = None
            while remaining:
                chunk = source.read(min(remaining, 65536))
                if not chunk:
                    raise EOFError("guest disconnected before completing the upload")
                if write_error is None:
                    try:
                        target.write(chunk)
                    except OSError as error:
                        write_error = error
                remaining -= len(chunk)
            if write_error is not None:
                raise write_error
        os.link(temporary, name, src_dir_fd=directory, dst_dir_fd=directory)
    finally:
        os.unlink(temporary, dir_fd=directory)


def serve(link, directory):
    with link.makefile("rb") as source:
        while request := source.readline(280):
            if not request.endswith(b"\n"):
                raise ValueError("incomplete exchange request")
            command, _, argument = request[:-1].partition(b" ")
            try:
                if command == b"LIST" and not argument:
                    names = []
                    for item in sorted(os.listdir(directory)):
                        name = os.fsencode(item)
                        if not valid_name(name) or name.startswith(b"."):
                            continue
                        mode = os.stat(name, dir_fd=directory, follow_symlinks=False).st_mode
                        if stat.S_ISREG(mode):
                            names.append(name)
                    payload = b"\n".join(names)
                    if len(payload) > LIMIT:
                        raise ValueError("folder listing too large")
                    send(link, b"OK %d" % len(payload), payload)
                elif command == b"GET" and valid_name(argument):
                    fd = os.open(argument, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK,
                                 dir_fd=directory)
                    with os.fdopen(fd, "rb") as file:
                        if not stat.S_ISREG(os.fstat(file.fileno()).st_mode):
                            raise ValueError("expected a regular file")
                        payload = file.read(LIMIT + 1)
                    if len(payload) > LIMIT:
                        raise ValueError("file exceeds the exchange size limit")
                    send(link, b"OK %d" % len(payload), payload)
                elif command == b"PUT":
                    length, _, name = argument.partition(b" ")
                    if not length.isdigit() or not valid_name(name) or int(length) > LIMIT:
                        raise ValueError("invalid upload request")
                    try:
                        os.stat(name, dir_fd=directory, follow_symlinks=False)
                    except FileNotFoundError:
                        pass
                    else:
                        raise FileExistsError("destination already exists")
                    receive_file(link, directory, name, source, int(length))
                    send(link, b"OK")
                else:
                    raise ValueError("invalid exchange request")
            except (OSError, ValueError) as error:
                message = str(error).splitlines()[0][:220].encode("ascii", "replace")
                send(link, b"ERR " + message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", help="folder to share with GS/OS")
    parser.add_argument("--socket", default="build/exchange.sock")
    args = parser.parse_args()

    try:
        with socket.socket(socket.AF_UNIX) as link:
            directory = os.open(args.folder, os.O_RDONLY | os.O_DIRECTORY)
            try:
                link.connect(args.socket)
                print(f"Sharing {os.path.abspath(args.folder)} with GS/OS", flush=True)
                serve(link, directory)
            finally:
                os.close(directory)
    except (EOFError, OSError, ValueError) as error:
        print(f"exchange: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
