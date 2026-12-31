"""Installs the app on an emulator, plays a test song, opens every panel and saves screenshots + log to shots/."""
import math, os, random, re, struct, subprocess, time, wave
PKG = "com.milkdrop3.player"
os.makedirs("shots", exist_ok=True)
def adb(*a, ok=True):
    r = subprocess.run(["adb", *a], capture_output=True)
    if ok and r.returncode: print("adb", a, r.stderr.decode()[-300:])
    return r.stdout
sh = lambda c: adb("shell", c).decode(errors="replace")
n = 0
def shot(name):
    global n; n += 1
    open(f"shots/{n:02d}_{name}.png", "wb").write(adb("exec-out", "screencap", "-p")); print("shot", name, "alive" if sh(f"pidof {PKG}").strip() else "DEAD")
def nodes():
    sh("rm -f /sdcard/u.xml"); print(sh("uiautomator dump /sdcard/u.xml")[:120].strip()); x = sh("cat /sdcard/u.xml"); out = {}
    for m in re.finditer(r'text="([^"]*)"[^>]*?content-desc="([^"]*)"[^>]*?bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', x):
        t, d, a, b, c, e = m.groups(); out.setdefault(d or t, ((int(a) + int(c)) // 2, (int(b) + int(e)) // 2))
    return out
def tap(what):
    P = {"Music": (.154, .417), "Presets": (.327, .417), "Neo": (.484, .417), "Effects": (.642, .417), "Settings": (.83, .417), "Microphone": (.648, .466), "V2": (.577, .092)}
    if what in P: p = (int(w * P[what][0]), int(h * P[what][1]))
    elif isinstance(what, str):
        p = nodes().get(what)
        if not p: print("NOT FOUND", what); return
    else: p = what
    sh(f"input tap {p[0]} {p[1]}")
# 140 BPM test songs: kick, snare, hats, a breakdown and a drop
def song(name, secs, base):
    random.seed(1); fr = bytearray(); ph = 0.0; R = 44100
    for i in range(secs * R):
        t = i / R; bt = t % (60 / 140); br = 10 < t < 18; ph += 2 * math.pi * (48 + 110 * math.exp(-bt * 32)) / R; nz = random.random() * 2 - 1; s = (t + 60 / 140) % (120 / 140)
        q = (0 if br else .7 * math.exp(-bt * 8) * math.sin(ph)) + .25 * math.exp(-s * 18) * nz + (.04 if br else .12) * math.sin(t * 2 * math.pi * base * (1 + int(t * 2 % 4) * .25)); v = int(max(-1, min(1, q)) * 30000); fr += struct.pack("<hh", v, v)
    w = wave.open(name, "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes(bytes(fr)); w.close()
song("Test One.wav", 32, 220); song("Test Two.wav", 12, 330)
subprocess.run("ffmpeg -v error -y -i 'Test Two.wav' -b:a 192k 'Test Two.mp3' ; ffmpeg -v error -y -i 'Test One.wav' 'Test One.flac'", shell=True)
adb("install", "-r", "-g", "MilkDrop3-test.apk"); adb("logcat", "-c")
sh("mkdir -p /sdcard/Music")
files = [f for f in ("Test One.flac", "Test Two.mp3") if os.path.exists(f)] or ["Test One.wav"]
for f in files: adb("push", f, "/sdcard/Music/" + f)
sh("am broadcast -a android.intent.action.MEDIA_SCANNER_SCAN_FILE -d file:///sdcard/Music"); sh("content call --uri content://media --method scan_volume --arg external_primary"); time.sleep(4)
q = sh("content query --uri content://media/external/audio/media --projection _id:_display_name"); print(q)
sh("settings put system accelerometer_rotation 0"); sh("settings put secure immersive_mode_confirmations confirmed"); sh("settings put global hide_error_dialogs 1"); time.sleep(20)
sh(f"am start -W -n {PKG}/.MainActivity"); time.sleep(12); shot("start")
ids = {m[1]: m[0] for m in re.findall(r"_id=(\d+), _display_name=(.*)", q)}
for f in files:
    i = ids.get(f)
    if i: print(sh(f"am start -a android.intent.action.VIEW -t audio/* -d content://media/external/audio/media/{i} --grant-read-uri-permission {PKG}/.MainActivity")); time.sleep(3)
time.sleep(4); shot("playing"); time.sleep(5); shot("hidden")
w, h = map(int, re.findall(r"(\d+)x(\d+)", sh("wm size"))[-1])
mid = (w // 2, h // 3)
def show(): sh(f"input tap {mid[0]} {mid[1]}"); time.sleep(1)
LIST, TUNE = (w * 42 // 341, h * 721 // 760), (w * 299 // 341, h * 721 // 760)          # the two buttons at the ends of the player card
def panel(b): show(); tap(b); time.sleep(3)
show(); shot("controls"); time.sleep(6); panel(LIST); shot("music")
tap("Presets"); time.sleep(2); shot("presets"); tap("Neo"); time.sleep(3); shot("neo_top")
def scroll(k=1):
    for _ in range(k): sh(f"input swipe {w//4} {h*76//100} {w//4} {h*46//100} 500"); time.sleep(1.5)
scroll(); shot("neo_mid"); scroll(); shot("neo_scenes")
for y in (.50, .58, .66): sh(f"input tap {w//4} {int(h * y)}"); time.sleep(9); shot("neo_show")
scroll(2); shot("neo_end"); tap("Effects"); time.sleep(1.5); shot("effects"); tap("Settings"); time.sleep(1.5); shot("settings"); tap(mid); time.sleep(2); shot("scene_full")
sh(f"input tap {mid[0]} {mid[1]}"); time.sleep(1); tap("V2"); time.sleep(1.5); shot("switched_to_v1"); time.sleep(6); shot("v1_running"); sh(f"input tap {mid[0]} {mid[1]}"); time.sleep(1); tap("V2"); time.sleep(2); shot("switched_back")
time.sleep(5); panel(TUNE); tap("Neo"); time.sleep(2); sh("settings put system user_rotation 1"); time.sleep(6); shot("land_neo"); sh("settings put system user_rotation 0"); time.sleep(3)
sh(f"am crash {PKG}"); time.sleep(3); sh(f"am start -n {PKG}/.MainActivity"); time.sleep(1.5); sh(f"am crash {PKG}"); time.sleep(3); sh(f"am start -n {PKG}/.MainActivity"); time.sleep(9); show(); shot("after_crash")
sh("settings put system user_rotation 0"); time.sleep(3)
sh("input keyevent HOME"); time.sleep(3); print("media:", re.findall(r"state=PlaybackState.*", sh("dumpsys media_session"))[:2]); sh("cmd statusbar expand-notifications"); time.sleep(2); shot("notification"); sh("cmd statusbar collapse")
sh(f"am start -n {PKG}/.MainActivity"); time.sleep(5); shot("back"); panel(LIST); tap("Microphone"); time.sleep(4); shot("mic"); tap((int(w * .37), int(h * .522))); time.sleep(4); shot("apps_ask")
sh(f"input tap {int(w * .765)} {int(h * .672)}"); time.sleep(8)
shot("apps"); print(sh("dumpsys media_projection")[:300], sh("dumpsys activity services com.milkdrop3.player | grep -iE 'isForeground|types'")[:300]); sh("input keyevent HOME"); time.sleep(4); sh(f"am start -n {PKG}/.MainActivity"); time.sleep(6); shot("apps_back")
log = adb("logcat", "-d").decode(errors="replace"); open("shots/log.txt", "w").write(log)
print("\n".join(l for l in log.splitlines() if "FATAL" in l or "AndroidRuntime" in l or "Fatal signal" in l or "md3" in l.lower() and " E " in l)[:6000])
