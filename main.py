import os, subprocess, time
from pathlib import Path
import re



config_file = "cs2_tracker_config.txt"
key_file = "leetify_key.txt"




def find_file():
    for root, dirs, files in os.walk("/"):
        if "cs2.sh" in files:
            return os.path.join(root, "cs2.sh")
    return None




if os.path.exists(config_file):
    # File exists, read and print its contents
    with open(config_file, "r") as f:
        path = f.read().strip()

    print(f"Found cached path: {path}")

else:
    print("Locating cs2 installation...   (this takes time on first launch, please be patient :3)")
    path = find_file()
    # File doesn't exist, create it
    with open(config_file, "w") as f:
        f.write(path)
    print(f"Found and stored path: {path}")




if os.path.exists(key_file):
    # File exists, read and print its contents
    with open(key_file, "r") as f:
        key = f.read().strip()

    print(f"Found cached key: {key}")

else:
    print("Sorry! This is a one-time setup, but you have to get a leetify key. Go here and make a key please! https://leetify.com/app/developer")
    key = input("Enter your leetify key: ")
    # File doesn't exist, create it
    with open(key_file, "w") as f:
        f.write(key)
    print("thanks! promise you only gotta do this once :D")







def setup_cs2_configs():
    # /.../game/cs2.sh -> /.../game
    game_dir = Path(path).parent
    cfg_dir = game_dir / "csgo" / "cfg"

    cfg_dir.mkdir(parents=True, exist_ok=True)

    # tracker.cfg (overwrite every time, just like the C++ version)
    tracker_cfg = cfg_dir / "tracker.cfg"
    with open(tracker_cfg, "w") as f:
        f.write("// CS2 Hacker Tracker Config\n")
        f.write('bind "F9" "status; voice_show_mute"\n')

    print("[SUCCESS] Configured tracker.cfg (F9 bound to status; voice_show_mute)")

    autoexec = cfg_dir / "autoexec.cfg"

    already_hooked = False

    if autoexec.exists():
        with open(autoexec, "r") as f:
            for line in f:
                if "exec tracker.cfg" in line:
                    already_hooked = True
                    print("[INFO] autoexec.cfg already hooked to exec tracker.cfg")
                    break

    if not already_hooked:
        with open(autoexec, "a") as f:
            f.write("\n// CS2 Hacker Tracker Hook\n")
            f.write("exec tracker.cfg\n")

        print("[SUCCESS] Hooked autoexec.cfg")

setup_cs2_configs()



def is_cs2_running():
    result = subprocess.run(
        ["pgrep", "-f", "cs2"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL
    )
    return result.returncode == 0


def launch_cs2():
    subprocess.Popen(["steam", "-applaunch", "730", "-condebug"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

if is_cs2_running():
    print("\n[!] CS2 is currently running.")
    print("    [1] Relaunch CS2 automatically with console logging (-condebug)")
    print("    [2] Continue (I manually added -condebug to Steam launch options)")

    while True:
        choice = input("Select option (1/2): ").strip()
        if choice in ("1", "2"):
            break

    if choice == "1":
        print("[WAIT] Please exit CS2 so it can be relaunched...")

        while is_cs2_running():
            time.sleep(1)

        print("[INFO] CS2 closed. Relaunching with -condebug...")
        launch_cs2()

else:
    print("\n[?] CS2 is not currently running.")
    print("    [1] Launch CS2 automatically with -condebug")
    print("    [2] Skip launch")

    while True:
        choice = input("Select option (1/2): ").strip()
        if choice in ("1", "2"):
            break

    if choice == "1":
        launch_cs2()


console_log = Path(path).parent / "csgo" / "console.log"


player_pattern = re.compile(
    r"\[Client\]\s+\d+\s+\d+:\d+\s+\d+\s+\d+\s+\w+\s+\d+\s+'([^']+)'"
)

def follow_console(console_log):
    with open(console_log, "r") as f:
        # Start watching from the end of the file
        f.seek(0, 2)

        while True:
            line = f.readline()

            if not line:
                time.sleep(0.1)
                continue

            match = player_pattern.search(line)
            if match:
                print(match.group(1))

follow_console(console_log)