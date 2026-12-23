#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""TCP relay so the FreeBSD VMs of a worker host reach the shared Bazel cache.

    cache-relay.py DEST_HOST:PORT [LISTEN_PORT] [LISTEN_HOST]

A VM on QEMU user networking sees its host as 10.0.2.2, so the host listens on its loopback (default 127.0.0.1:9200) and
forwards every connection to the cache server. It is a dumb byte pipe: no caching, no authentication, nothing logged but
errors. Run it under nohup or a service manager; stop it by its process id. Standard library only.
"""
import asyncio
import sys


async def pipe(r, w):
    try:
        while True:
            data = await r.read(1 << 16)
            if not data:
                break
            w.write(data)
            await w.drain()
    except (ConnectionError, asyncio.CancelledError):
        pass
    finally:
        try:
            w.close()
        except Exception:
            pass


async def handle(dest, reader, writer):
    host, port = dest
    try:
        ur, uw = await asyncio.wait_for(asyncio.open_connection(host, port), 10)
    except Exception as e:
        print("cache-relay: cannot reach %s:%d: %s" % (host, port, e), file=sys.stderr, flush=True)
        writer.close()
        return
    await asyncio.gather(pipe(reader, uw), pipe(ur, writer))


async def main():
    if len(sys.argv) < 2 or ":" not in sys.argv[1]:
        sys.exit(__doc__)
    h, p = sys.argv[1].rsplit(":", 1)
    listen = int(sys.argv[2]) if len(sys.argv) > 2 else 9200
    bind = sys.argv[3] if len(sys.argv) > 3 else "127.0.0.1"
    srv = await asyncio.start_server(lambda r, w: handle((h, int(p)), r, w), bind, listen)
    async with srv:
        await srv.serve_forever()


asyncio.run(main())
