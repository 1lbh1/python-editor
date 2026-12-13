#!/usr/bin/env python3
"""一次性生成 update.json / update2.json / update3.json。

三份内容必须一致，以前手工改老是漏一份，现在只改这里的参数重跑一遍就行。

用法：
    python3 scripts/gen_manifests.py --ver 1.6.5 --setup https://... --sha256 <64位hex> \
        --size 14594560 --note "更新说明"

加密不是安全边界，只是防随手改文案：
    update.json  = 明文
    update2.json = base64(xor(明文)) | base64(明文)     密文在前
    update3.json = base64(明文) | base64(xor(明文))     明文在前
"""
import argparse
import base64
import json
import os


def mask(text: str) -> str:
    raw = text.encode("utf-8")
    out = bytes(c ^ ((0x5B + i * 31) & 0xFF) for i, c in enumerate(raw))
    return base64.b64encode(out).decode()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ver", required=True)
    ap.add_argument("--setup", required=True)
    ap.add_argument("--sha256", default="")
    ap.add_argument("--size", type=int, default=0)
    ap.add_argument("--note", required=True)
    ap.add_argument("--page", default="https://github.com/1lbh1/python-editor")
    ap.add_argument("--out", default=".")
    a = ap.parse_args()

    data = {"ver": a.ver, "setup": a.setup, "page": a.page, "note": a.note}
    if a.sha256:
        data["sha256"] = a.sha256.lower()
    if a.size:
        data["size"] = a.size

    plain = json.dumps(data, ensure_ascii=False)
    b64 = base64.b64encode(plain.encode("utf-8")).decode()

    files = {
        "update.json": plain,
        "update2.json": mask(plain) + "|" + b64,
        "update3.json": b64 + "|" + mask(plain),
    }
    for name, body in files.items():
        path = os.path.join(a.out, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(body)
        print("wrote", path, len(body))


if __name__ == "__main__":
    main()
