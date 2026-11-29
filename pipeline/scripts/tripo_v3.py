#!/usr/bin/env python3
"""Minimal Tripo OpenAPI v3 client (NAEON heroes).

Key is read from TRIPO_API_KEY (env or repo .env); it is never printed or logged.
Base URL: TRIPO_V3_BASE (default https://openapi.tripo3d.ai/v3).

Subcommands:
  balance
  upload <file>...                      -> prints file tokens
  multiview --front F [--left L] [--back B] [--right R] [--face-limit N] [--json extra]
  rig-check <task_id>
  rig <task_id> [--spec mixamo] [--rig-model v3.0-20260909] [--rig-type biped]
  retarget <rig_task_id> --anims preset:idle,preset:walk [--in-place]
  wait <task_id> [--out file.glb]       -> polls, downloads model_url
All calls append a JSON line to --log (default pipeline/local/tripo_v3/log.jsonl).
"""
import argparse, json, os, sys, time, uuid
from pathlib import Path
import requests

ROOT = Path(__file__).resolve().parents[2]
BASE = os.getenv("TRIPO_V3_BASE", "https://openapi.tripo3d.ai/v3").rstrip("/")


def load_key() -> str:
    key = os.getenv("TRIPO_API_KEY", "")
    if key:
        return key
    env = ROOT / ".env"
    if env.is_file():
        for line in env.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line.startswith("TRIPO_API_KEY="):
                return line.split("=", 1)[1].strip().strip('"').strip("'")
    sys.exit("ERROR: TRIPO_API_KEY not configured")


KEY = load_key()
AUTH = {"Authorization": f"Bearer {KEY}"}
LOG = ROOT / "pipeline/local/tripo_v3/log.jsonl"


def log(entry: dict) -> None:
    LOG.parent.mkdir(parents=True, exist_ok=True)
    entry["ts"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    with LOG.open("a", encoding="utf-8") as f:
        f.write(json.dumps(entry, ensure_ascii=False) + "\n")


def check(r: requests.Response) -> dict:
    try:
        j = r.json()
    except Exception:
        sys.exit(f"HTTP {r.status_code}: non-JSON response ({r.text[:300]})")
    if r.status_code >= 400 or j.get("code", 0) != 0:
        log({"error": j, "status": r.status_code, "url": r.url})
        sys.exit(f"API error HTTP {r.status_code}: {json.dumps(j, ensure_ascii=False)[:600]}")
    return j.get("data", j)


def get(path):
    return check(requests.get(BASE + path, headers=AUTH, timeout=60))


def post(path, body):
    d = check(requests.post(BASE + path, headers={**AUTH, "Content-Type": "application/json"},
                            json=body, timeout=120))
    log({"post": path, "body": body, "resp": d})
    return d


def balance():
    d = get("/account/balance")
    log({"balance": d})
    return d


def upload(p):
    with open(p, "rb") as f:
        d = check(requests.post(BASE + "/files", headers=AUTH,
                                files={"file": (Path(p).name, f, "image/png" if p.endswith(".png") else "application/octet-stream")},
                                timeout=300))
    log({"upload": str(p), "resp": d})
    return d["file_token"]


def wait(task_id, out=None, interval=10, timeout=3600):
    t0 = time.time(); last = None
    while True:
        d = get(f"/tasks/{task_id}")
        st = d.get("status"); pr = d.get("progress")
        if (st, pr) != last:
            print(f"[{int(time.time()-t0)}s] {task_id} {st} {pr}", flush=True); last = (st, pr)
        if st in ("success", "failed", "cancelled", "banned", "expired", "unknown"):
            break
        if time.time() - t0 > timeout:
            sys.exit("timeout")
        time.sleep(interval)
    safe = {k: v for k, v in d.items()}
    log({"task": task_id, "result": safe})
    print(json.dumps({k: d.get(k) for k in ("type", "status", "credits_consumed", "output")}, ensure_ascii=False, indent=1))
    if st != "success":
        sys.exit(2)
    url = (d.get("output") or {}).get("model_url") or (d.get("output") or {}).get("model")
    if out and url:
        Path(out).parent.mkdir(parents=True, exist_ok=True)
        with requests.get(url, stream=True, timeout=600) as r:
            r.raise_for_status()
            with open(out, "wb") as f:
                for chunk in r.iter_content(1 << 20):
                    f.write(chunk)
        print("saved", out, Path(out).stat().st_size)
    img = (d.get("output") or {}).get("rendered_image_url")
    if out and img:
        r = requests.get(img, timeout=120)
        if r.ok:
            Path(str(out) + ".preview" + Path(img.split("?")[0]).suffix).write_bytes(r.content)
    return d


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("balance")
    u = sub.add_parser("upload"); u.add_argument("files", nargs="+")
    m = sub.add_parser("multiview")
    for v in ("front", "left", "back", "right"):
        m.add_argument(f"--{v}")
    m.add_argument("--face-limit", type=int, default=80000)
    m.add_argument("--json", default="{}")
    rc = sub.add_parser("rig-check"); rc.add_argument("task")
    rg = sub.add_parser("rig"); rg.add_argument("task"); rg.add_argument("--spec", default="mixamo")
    rg.add_argument("--rig-model", default="v3.0-20260909"); rg.add_argument("--rig-type", default="biped")
    rt = sub.add_parser("retarget"); rt.add_argument("task"); rt.add_argument("--anims", required=True)
    rt.add_argument("--in-place", action="store_true")
    w = sub.add_parser("wait"); w.add_argument("task"); w.add_argument("--out")
    a = ap.parse_args()

    if a.cmd == "balance":
        print(json.dumps(balance()))
    elif a.cmd == "upload":
        for p in a.files:
            print(p, upload(p))
    elif a.cmd == "multiview":
        inputs = [{v: getattr(a, v)} for v in ("front", "left", "back", "right") if getattr(a, v)]
        body = {"inputs": inputs, "model": "v3.1-20260211", "geometry_quality": "detailed",
                "texture": True, "pbr": True, "texture_quality": "detailed",
                "face_limit": a.face_limit, "texture_alignment": "original_image"}
        body.update(json.loads(a.json))
        print(post("/generation/multiview-to-model", body)["task_id"])
    elif a.cmd == "rig-check":
        print(post("/animations/rig-check", {"input": a.task})["task_id"])
    elif a.cmd == "rig":
        print(post("/animations/rig", {"input": a.task, "model": a.rig_model, "rig_type": a.rig_type,
                                       "spec": a.spec, "out_format": "glb"})["task_id"])
    elif a.cmd == "retarget":
        print(post("/animations/retarget", {"input": a.task, "animations": a.anims.split(","),
                                            "out_format": "glb", "animate_in_place": a.in_place})["task_id"])
    elif a.cmd == "wait":
        wait(a.task, a.out)


if __name__ == "__main__":
    main()
