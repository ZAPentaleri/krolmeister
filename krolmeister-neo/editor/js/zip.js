// Part of the Krolmeister Project (2019-2026).
// ZIP files, small and self-contained: the writer stores every member uncompressed (method 0), as NEO packages
// are; the reader takes stored members and deflated ones (through the browser's own DecompressionStream).
(function (root) {
    "use strict";

    const CRC_TABLE = (() => {
        const t = new Uint32Array(256);
        for (let n = 0; n < 256; n++) {
            let c = n;
            for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
            t[n] = c >>> 0;
        }
        return t;
    })();

    function crc32(bytes) {
        let c = 0xFFFFFFFF;
        for (let i = 0; i < bytes.length; i++) c = CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
        return (c ^ 0xFFFFFFFF) >>> 0;
    }

    const utf8 = new TextEncoder();

    // members: [[name, Uint8Array], ...] in the order wanted. Returns a Uint8Array. Every member is dated
    // 2026-01-01 00:00, so the same files always make the same bytes.
    function write(members) {
        const DOS_TIME = 0, DOS_DATE = ((2026 - 1980) << 9) | (1 << 5) | 1;
        const locals = [], centrals = [];
        let offset = 0;
        for (const [name, data] of members) {
            const nameBytes = utf8.encode(name);
            const crc = crc32(data);
            const size = data.length;
            if (size > 0xFFFFFFFE || offset > 0xFFFFFFFE) throw new Error("the package is too large for a plain ZIP");
            const head = new DataView(new ArrayBuffer(30));
            head.setUint32(0, 0x04034b50, true);
            head.setUint16(4, 20, true);
            head.setUint16(6, 0x0800, true);              // (names in UTF-8)
            head.setUint16(8, 0, true);                   // stored
            head.setUint16(10, DOS_TIME, true);
            head.setUint16(12, DOS_DATE, true);
            head.setUint32(14, crc, true);
            head.setUint32(18, size, true);
            head.setUint32(22, size, true);
            head.setUint16(26, nameBytes.length, true);
            head.setUint16(28, 0, true);
            locals.push(new Uint8Array(head.buffer), nameBytes, data);
            const cen = new DataView(new ArrayBuffer(46));
            cen.setUint32(0, 0x02014b50, true);
            cen.setUint16(4, 20, true);
            cen.setUint16(6, 20, true);
            cen.setUint16(8, 0x0800, true);
            cen.setUint16(10, 0, true);
            cen.setUint16(12, DOS_TIME, true);
            cen.setUint16(14, DOS_DATE, true);
            cen.setUint32(16, crc, true);
            cen.setUint32(20, size, true);
            cen.setUint32(24, size, true);
            cen.setUint16(28, nameBytes.length, true);
            cen.setUint32(42, offset, true);
            centrals.push(new Uint8Array(cen.buffer), nameBytes);
            offset += 30 + nameBytes.length + size;
        }
        const centralSize = centrals.reduce((s, b) => s + b.length, 0);
        const end = new DataView(new ArrayBuffer(22));
        end.setUint32(0, 0x06054b50, true);
        end.setUint16(8, members.length, true);
        end.setUint16(10, members.length, true);
        end.setUint32(12, centralSize, true);
        end.setUint32(16, offset, true);
        const parts = locals.concat(centrals, [new Uint8Array(end.buffer)]);
        const out = new Uint8Array(parts.reduce((s, b) => s + b.length, 0));
        let at = 0;
        for (const p of parts) { out.set(p, at); at += p.length; }
        return out;
    }

    async function inflateRaw(bytes) {
        if (typeof DecompressionStream === "undefined") throw new Error("this browser cannot read compressed ZIP members");
        const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("deflate-raw"));
        return new Uint8Array(await new Response(stream).arrayBuffer());
    }

    // A ZIP's members: [[name, Uint8Array], ...]; folders are left out.
    async function read(bytes) {
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        let end = -1;
        for (let i = bytes.length - 22; i >= Math.max(0, bytes.length - 22 - 65535); i--) {
            if (view.getUint32(i, true) === 0x06054b50) { end = i; break; }
        }
        if (end < 0) throw new Error("not a ZIP file");
        const count = view.getUint16(end + 10, true);
        let at = view.getUint32(end + 16, true);
        if (at === 0xFFFFFFFF) throw new Error("ZIP64 files are not read here");
        const decoder = new TextDecoder();
        const out = [];
        for (let k = 0; k < count; k++) {
            if (view.getUint32(at, true) !== 0x02014b50) throw new Error("the ZIP's list of files is damaged");
            const method = view.getUint16(at + 10, true);
            const size = view.getUint32(at + 20, true);
            const nameLen = view.getUint16(at + 28, true), extraLen = view.getUint16(at + 30, true), noteLen = view.getUint16(at + 32, true);
            const local = view.getUint32(at + 42, true);
            const name = decoder.decode(bytes.subarray(at + 46, at + 46 + nameLen));
            at += 46 + nameLen + extraLen + noteLen;
            if (name.endsWith("/")) continue;
            const lName = view.getUint16(local + 26, true), lExtra = view.getUint16(local + 28, true);
            const dataAt = local + 30 + lName + lExtra;
            const raw = bytes.subarray(dataAt, dataAt + size);
            let data;
            if (method === 0) data = raw.slice();
            else if (method === 8) data = await inflateRaw(raw);
            else throw new Error(name + ": compression method " + method + " is not read here");
            out.push([name, data]);
        }
        return out;
    }

    const NeoZip = { crc32, write, read };
    root.NeoZip = NeoZip;
    if (typeof module !== "undefined" && module.exports) module.exports = NeoZip;
})(typeof self !== "undefined" ? self : globalThis);
