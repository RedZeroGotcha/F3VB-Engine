"""Desmontagem ANOTADA dos scripts AMX da demo, usando a informação de depuração que os .amx trazem.

Os scripts da demo foram compilados com depuração: o código tem instruções FILE (nome do .sma/.inc),
LINE (linha do fonte) e SYMBOL (nome de cada variável, array e função). SYMBOL = size, endereço,
ident (1 variável, 3 array, 4 referência a array, 9 função), vclass (0 global, 1 local, 2 static), nome.
Com isso a desmontagem mostra os nomes originais (p_InitiateDialogue, g_fvStartPoint, oper1...) e os
nomes das funções chamadas por CALL, e vira um texto legível para estudar o comportamento.
A saída é DERIVADA DO JOGO: serve para estudo e não deve ser publicada nem entrar no pacote.
"""
from __future__ import annotations

import struct

from .amxdis import analyze_amx, parse_header


def _sym(p):
    pl = struct.pack(f"<{len(p)}i", *p)
    addr = struct.unpack_from("<i", pl, 4)[0]
    ident, vclass = pl[8], pl[9]
    name = pl[12:].split(b"\0", 1)[0].decode("latin-1")
    return addr, ident, vclass, name


def annotated(d: bytes) -> str:
    r = analyze_amx(d)
    if "_ins" not in r:
        return "ERRO: " + "; ".join(r["errors"])
    h = parse_header(d)
    data = d[h["dat"]:h["hea"]] if h["hea"] > h["dat"] else b""
    ins, natives = r["_ins"], r["_natives"]
    pubs = {a // 4: n for a, n in r["_publics"]}
    funcs, globs, files = {}, {}, []
    for c, n, p in ins:
        if n == "SYMBOL":
            addr, ident, vclass, name = _sym(p)
            if ident == 9:
                funcs[addr // 4] = name
            elif vclass in (0, 2):
                globs[addr] = name
        elif n == "FILE":
            pl = struct.pack(f"<{len(p)}i", *p)
            files.append(pl[8:].split(b"\0", 1)[0].decode("latin-1").split("\\")[-1])
    for c, nm in pubs.items():
        funcs.setdefault(c, nm)

    def dstr(a):
        if not 0 <= a < len(data) or a % 4:
            return None
        s = []
        for k in range(a, min(len(data), a + 4 * 120), 4):
            v = struct.unpack_from("<i", data, k)[0]
            if v == 0:
                break
            if not 9 <= v < 256:
                return None
            s.append(chr(v))
        return "".join(s) if len(s) >= 2 else None

    def gname(a):
        if a in globs:
            return globs[a]
        best = max((k for k in globs if k <= a), default=None)
        if best is not None and a - best < 64:
            return f"{globs[best]}+{a - best}"
        return None

    out, local, cur_line = [], {}, None
    for c, n, p in ins:
        if n == "PROC":
            local = {}
            out.append(f"\n==== {funcs.get(c, f'func_{c * 4}')}" + ("  (public)" if c in pubs else ""))
            continue
        if n == "SYMBOL":
            addr, ident, vclass, name = _sym(p)
            if vclass == 1:
                local[addr] = name
            continue
        if n == "FILE":
            continue
        if n == "LINE":
            cur_line = p[0]
            continue
        note = ""
        if n == "SYSREQ.C" and 0 <= p[0] < len(natives):
            arg = "@" + natives[p[0]][1]
        elif n == "CALL":
            arg = funcs.get(p[0] // 4, f"func_{p[0]}")
        elif n in ("LOAD.S.pri", "LOAD.S.alt", "STOR.S.pri", "STOR.S.alt", "ADDR.pri", "ADDR.alt", "PUSH.S",
                   "LREF.S.pri", "LREF.S.alt", "SREF.S.pri", "SREF.S.alt", "INC.S", "DEC.S", "ZERO.S", "PUSH.ADR"):
            arg = local.get(p[0], str(p[0]))
            if p[0] >= 12 and p[0] not in local:
                arg = f"arg{(p[0] - 12) // 4}"
        elif n in ("LOAD.pri", "LOAD.alt", "STOR.pri", "STOR.alt", "PUSH", "INC", "DEC", "ZERO", "LREF.pri",
                   "LREF.alt", "SREF.pri", "SREF.alt"):
            arg = gname(p[0]) or str(p[0])
        elif n in ("CONST.pri", "CONST.alt", "PUSH.C"):
            v = p[0]
            arg = str(v)
            s = dstr(v)
            g = gname(v)
            if s:
                note = f'  "{s}"'
            elif g and v >= 0 and n != "PUSH.C":
                note = f"  &{g}"
            if v not in (0, 1) and (v & 0x7F800000) and -1e7 < struct.unpack("<f", struct.pack("<i", v))[0] < 1e7 \
                    and abs(struct.unpack("<f", struct.pack("<i", v))[0]) > 1e-4 and v > 0x30000000:
                note += f"  ({struct.unpack('<f', struct.pack('<i', v))[0]:g}f)"
        elif n == "CASETBL":
            arg = f"default {p[1]}: " + ", ".join(f"{p[2 + 2 * k]}->{p[3 + 2 * k]}" for k in range(p[0]))
        else:
            arg = " ".join(str(x) for x in p)
        ln = f"L{cur_line}" if cur_line is not None else ""
        out.append(f"{c * 4:7d} {ln:>6}  {n:<11} {arg}{note}")
    return "\n".join(out)


if __name__ == "__main__":
    import sys
    for f in sys.argv[1:]:
        with open(f, "rb") as fh:
            print(annotated(fh.read()))
