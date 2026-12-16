#!/usr/bin/env python3
"""F64 lm_head margin analysis for the position-1 token disagreement.

The chained free-run device selected token 1850 at decode position 1 while the
frozen CPU-oracle chain reference selected 89598. This computes the vocabulary
logits in exact float64 (RMS-norm + tied Q6_K embedding head, dequantised per
ggml dequantize_row_q6_K) from BOTH position-1 hidden states, plus the two
position-0 hidden states as validation (both sides selected 261).

Host/simulator evidence only; NO HARDWARE, NO THROUGHPUT.

usage: pos1_token_margin.py <gguf> <hidden1:label> <hidden2:label> ...
  hidden files are 2560-F32 little-endian vectors.
"""
import struct
import sys

import numpy as np

GGUF_T = {0: ('<B', 1), 1: ('<b', 1), 2: ('<H', 2), 3: ('<h', 2), 4: ('<I', 4),
          5: ('<i', 4), 6: ('<f', 4), 7: ('<?', 1), 10: ('<Q', 8), 11: ('<q', 8),
          12: ('<d', 8)}
STR, ARR = 8, 9
Q6K, F32 = 14, 0


def read_str(f):
    n = struct.unpack('<Q', f.read(8))[0]
    return f.read(n).decode('utf-8')


def main():
    gguf, specs = sys.argv[1], sys.argv[2:]
    with open(gguf, 'rb') as f:
        assert f.read(4) == b'GGUF', 'not a GGUF'
        version = struct.unpack('<I', f.read(4))[0]
        n_tensors, n_kv = struct.unpack('<QQ', f.read(16))
        print(f'GGUF v{version} tensors={n_tensors} kv={n_kv}')
        meta = {}
        for _ in range(n_kv):
            key = read_str(f)
            t = struct.unpack('<I', f.read(4))[0]
            if t == STR:
                v = read_str(f)
            elif t == ARR:
                et = struct.unpack('<I', f.read(4))[0]
                cnt = struct.unpack('<Q', f.read(8))[0]
                if et == STR:
                    v = [read_str(f) for _ in range(cnt)]
                else:
                    fmt, sz = GGUF_T[et]
                    v = struct.unpack(f'<{cnt}{fmt[1:]}', f.read(cnt * sz))
            else:
                fmt, sz = GGUF_T[t]
                v = struct.unpack(fmt, f.read(sz))[0]
            meta[key] = v
        tensors = {}
        for _ in range(n_tensors):
            name = read_str(f)
            nd = struct.unpack('<I', f.read(4))[0]
            dims = struct.unpack(f'<{nd}Q', f.read(8 * nd))
            ty, off = struct.unpack('<IQ', f.read(12))
            tensors[name] = (dims, ty, off)
        align = meta.get('general.alignment', 32)
        pos = f.tell()
        data_off = (pos + align - 1) // align * align
        print('eps-like metadata:',
              {k: v for k, v in meta.items() if 'eps' in k or 'rms' in k.lower()})
        emb = tensors['token_embd.weight']
        norm = tensors['output_norm.weight']
        assert emb[1] == Q6K, f'token_embd type {emb[1]} != Q6_K(14)'
        assert norm[1] == F32, f'output_norm type {norm[1]} != F32'
        ncols, nrows = emb[0]  # [2560, vocab]
        eps = meta.get('f32.rms_norm_eps', meta.get('f32.attention.rms_norm_eps',
                      meta.get('qwen35.rms_norm_eps', 1e-6)))
        print(f'token_embd dims={emb[0]} offset={emb[2]}; '
              f'output_norm offset={norm[2]}; eps={eps}')

        # ---- exact F64 dequant of the tied head: weight = d * sc * (q - 32),
        # per ggml dequantize_row_q6_K (see ggml-quants.c)
        bps = ncols // 256 * 210  # 210 bytes per 256-element block
        f.seek(data_off + emb[2])
        w = np.zeros((nrows, ncols), dtype=np.float64)
        CH = 65536
        nb = ncols // 256
        p = np.arange(ncols)
        b = p // 256
        pos = p % 256
        c = pos // 128
        r = pos % 128
        byte_ql = b * 210 + 64 * c + (r % 64)
        shr_n = np.where(r >= 64, 4, 0).astype(np.uint8)
        byte_qh = b * 210 + 128 + 32 * c + (r % 32)
        shr2 = np.array([0, 2, 4, 6], dtype=np.uint8)[r // 32]
        byte_sc = b * 210 + 192 + pos // 16
        byte_d = b * 210 + 208
        for s0 in range(0, nrows, CH):
            s1 = min(s0 + CH, nrows)
            raw = np.frombuffer(f.read((s1 - s0) * bps), dtype=np.uint8)
            raw = raw.reshape(s1 - s0, bps)
            rawf = raw
            d = raw[:, 208::210].astype(np.uint16) | \
                (raw[:, 209::210].astype(np.uint16) << 8)  # (rows, nb) fp16 bits
            dv = d.astype(np.uint16)[:, b]
            w[s0:s1] = (
                (((rawf[:, byte_ql] >> shr_n) & 0xF) |
                 (((rawf[:, byte_qh] >> shr2) & 3) << 4)).astype(np.float64) - 32.0
            ) * (rawf[:, byte_sc].astype(np.int32) - 256 *
                 (rawf[:, byte_sc] > 127)).astype(np.float64) * \
                dv.view(np.float16).astype(np.float64)
    with open(gguf, 'rb') as fh:
        fh.seek(data_off + norm[2])
        nw = np.fromfile(fh, dtype='<f4', count=ncols).astype(np.float64)

    for spec in specs:
        path, label = spec.rsplit(':', 1)
        h = np.fromfile(path, dtype='<f4').astype(np.float64)
        assert h.size == ncols, f'{path}: {h.size} != {ncols}'
        x = h / np.sqrt(np.mean(h * h) + eps) * nw
        logits = w @ x
        top = np.argsort(-logits)[:5]
        order = {int(t): i for i, t in enumerate(top)}
        a, b = logits[1850], logits[89598]
        print(f'\n{label}: argmax={int(top[0])} top5={[int(t) for t in top]} '
              f'top5_logits={[float(logits[t]) for t in top]}')
        print(f'{label}: logit[1850]={float(a):.6f} '
              f'logit[89598]={float(b):.6f} margin(1850-89598)={float(a-b):+.6f}')
        # rank of the losing token
        rank_b = int((logits > b).sum())
        rank_a = int((logits > a).sum())
        print(f'{label}: rank(1850)={rank_a + 1} rank(89598)={rank_b + 1}')


if __name__ == '__main__':
    main()
