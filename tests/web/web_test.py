#!/usr/bin/env python3
# Drives the web UI (DSPicoDrive's code + VitaDrive's bridge) like a browser.
import http.client, json, os, subprocess, time, urllib.parse
passed = failed = 0
def check(cond, what):
    global passed, failed
    if cond: passed += 1
    else:
        failed += 1; print("  FAIL:", what)
for f in ("stop", "busy", "eject", "pin.txt"):
    if os.path.exists(f): os.remove(f)
proc = subprocess.Popen(["./web_harness"])
for _ in range(100):
    if os.path.exists("pin.txt"): break
    time.sleep(0.05)
pin = open("pin.txt").read()
def req(method, path, cookie=None):
    c = http.client.HTTPConnection("127.0.0.1", 18091, timeout=10)
    c.request(method, path, headers={"Cookie": cookie} if cookie else {})
    r = c.getresponse(); body = r.read(); h = dict(r.getheaders()); c.close()
    return r.status, h, body
st, h, page = req("GET", "/")
check(st == 200 and b"<title>VitaDrive</title>" in page and b"VitaDrive <small>" in page, "page says VitaDrive")
check(b"the DS" not in page and b"sharesd" not in page and b"Memory card: " in page, "no DS wording, no share-SD button")
check(req("GET", "/api/status")[0] == 401, "needs the PIN")
st, h, body = req("POST", "/api/login?pin=" + pin)
check(json.loads(body)["ok"], "login")
cookie = h.get("Set-Cookie", "").split(";")[0]
s = json.loads(req("GET", "/api/status", cookie)[2])
check(s["mounted"] is False and s["fs"] == "exFAT" and s["maxMiB"] == 30000, "status")
imgs = json.loads(req("GET", "/api/images", cookie)[2])
check(len(imgs) == 3 and imgs[0]["kind"] == "FATX (Xbox)" and imgs[1]["disc"] and imgs[2]["cue"], "image list")
d = json.loads(req("GET", "/api/info?name=" + urllib.parse.quote(imgs[0]["name"]), cookie)[2])
check(d["ok"] and d["format"] == "FATX (Xbox)" and d["sectors"] == (8 << 30) // 512 and "USB disk" in d["hint"], "details: FATX")
d = json.loads(req("GET", "/api/info?name=" + urllib.parse.quote('Album "<b>".cue'), cookie)[2])
check(d["ok"] and "CD/DVD" in d["hint"], "details: cue")
def act(p):
    return json.loads(req("POST", p, cookie)[2])
r = act("/api/mount?name=GAME.iso&mode=auto")
s = json.loads(req("GET", "/api/status", cookie)[2])
check(r["ok"] and s["cd"] and s["name"] == "GAME.iso", "mount ISO auto: CD")
check(not act("/api/mount?name=XBOX_HDD.img")["ok"], "second mount refused")
open("busy", "w").close(); time.sleep(0.1)
r = act("/api/unmount?force=0")
check(not r["ok"] and "PC" in r["msg"], "unmount refused while busy: " + r["msg"])
check(act("/api/unmount?force=1")["ok"], "forced unmount")
os.remove("busy")
r = act("/api/mount?name=XBOX_HDD.img&mode=ro")
s = json.loads(req("GET", "/api/status", cookie)[2])
check(r["ok"] and s["readOnly"] and not s["cd"], "read-only mount")
check(not act("/api/reinsert")["ok"], "nothing to reinsert")
open("eject", "w").close(); time.sleep(0.1)
check(json.loads(req("GET", "/api/status", cookie)[2])["hostEjected"], "host eject shown")
check(act("/api/reinsert")["ok"], "reinsert")
check(act("/api/unmount?force=0")["ok"], "unmount")
check(act("/api/mount?name=XBOX_HDD.img&mode=cd")["ok"] and json.loads(req("GET", "/api/status", cookie)[2])["cd"], "mount as disc")
act("/api/unmount?force=1")
check(act("/api/create?name=NEW&mib=64")["ok"], "create")
check(act("/api/delete?name=NEW.img")["ok"], "delete")
r = act("/api/sharesd")
check(not r["ok"] and "Vita" in r["msg"], "share SD not available")
open("stop", "w").close(); proc.wait(timeout=5)
print("web: %d checks passed, %d failed" % (passed, failed))
raise SystemExit(failed != 0)
