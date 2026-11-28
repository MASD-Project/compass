import plistlib
import struct
import sys

for p in sys.argv[1:]:
    d = open(p, 'rb').read()
    t = d[-512:]
    dfo, dfl = struct.unpack('>QQ', t[24:40])
    xo, xl = struct.unpack('>QQ', t[216:232])
    pl = plistlib.loads(d[xo:xo + xl])
    out = []
    for b in pl['resource-fork']['blkx']:
        m = b['Data']
        nchunks = struct.unpack('>I', m[200:204])[0]
        for i in range(nchunks):
            (typ, _c, so, sc, co, cl) = struct.unpack('>IIQQQQ', m[204 + 40 * i:244 + 40 * i])
            if co + cl > dfl:
                out.append((b['Name'].split('(')[-1][:14], i, hex(typ), co, cl))
    print('%-28s dataForkLen %8d chunks past the data fork: %s' % (p, dfl, out or 'none'))
