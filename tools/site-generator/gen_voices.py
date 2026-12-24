"""Generate distinct, natural-sounding Microsoft Neural human voice clips for all PWRSite NPCs.

Outputs 22050 Hz 16-bit mono PCM WAV files into tools/site-generator/audio/voices/
named <profile>_<line_id>.wav (e.g. m0_bump_0.wav, f3_ro_1.wav) and voice_manifest.json.
Skips existing WAV files so re-runs only synthesize new or changed lines.
"""
import asyncio
import json
import os
import subprocess
import sys
import tempfile
import time
import edge_tts

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(ROOT, "audio", "voices")
os.makedirs(OUT_DIR, exist_ok=True)

# 12 genuinely distinct natural human voices (6 Male + 6 Female)
VOICES = {
    "m0": ("en-US-AndrewNeural",      "+0%",  "+0Hz"),
    "m1": ("en-US-BrianNeural",       "+2%",  "+0Hz"),
    "m2": ("en-US-ChristopherNeural", "-2%",  "-2Hz"),
    "m3": ("en-US-EricNeural",        "+0%",  "+0Hz"),
    "m4": ("en-US-GuyNeural",         "+3%",  "+0Hz"),
    "m5": ("en-US-RogerNeural",       "-4%",  "-3Hz"),
    "f0": ("en-US-AriaNeural",        "+0%",  "+0Hz"),
    "f1": ("en-US-AvaNeural",         "+2%",  "+0Hz"),
    "f2": ("en-US-EmmaNeural",        "+0%",  "+0Hz"),
    "f3": ("en-US-JennyNeural",       "+2%",  "+0Hz"),
    "f4": ("en-US-MichelleNeural",    "-2%",  "+0Hz"),
    "f5": ("en-CA-ClaraNeural",       "+0%",  "+0Hz"),
}

ALL_PROFILES = list(VOICES.keys())

# Universal lines spoken by any NPC (synthesized for all 12 voice profiles)
UNIVERSAL_LINES = {
    # Physical bump / run-into reactions
    "bump_0": "Whoa, watch where you're going!",
    "bump_1": "Hey, excuse me!",
    "bump_2": "Easy there, plenty of room!",
    "bump_3": "Careful! Almost knocked me over.",
    "bump_4": "Hey, watch it!",
    "bump_5": "Oof, pardon you.",
    # Sprint slam reactions
    "slam_0": "Hey! Slow down, you almost flattened me!",
    "slam_1": "Whoa! What is the rush? Watch it!",
    "slam_2": "Are you kidding me? Look where you're running!",
    # Personal space / staring
    "space_0": "Uh, can I help you with something?",
    "space_1": "You're standing a little close, pal.",
    "space_2": "Need something, or just staring?",
    # Expected everyday reactions
    "climb_0": "Hey! Get off that vehicle!",
    "horn_0": "Alright, alright, I'm moving!",
    "horn_1": "Easy on the horn!",
    "rain_0": "Great, rain on my shift. Better get moving.",
    # Antagonize / fight / flee / calm
    "warn_0": "Excuse me? What is your problem?",
    "warn_1": "Hey, back off before I call Security.",
    "warn_2": "Whoa, easy! Keep walking.",
    "fight_0": "Alright, that's enough! Step up!",
    "fight_1": "You asked for it!",
    "flee_0": "Whoa, leave me alone!",
    "flee_1": "Security! Somebody help!",
    "calm_0": "Alright, alright, just keep it professional next time.",
    "follow_0": "You still hanging around? I have work to do.",
    "follow_1": "Nice chatting, but my supervisor is watching.",
    "follow_2": "Do you have somewhere you need to be?",
    # Vehicle hijack / impact / crash / fire witness
    "hijack_0": "Hey! What are you doing? Get off me!",
    "hijack_1": "Stop! Help, someone is taking my car!",
    "hit_car_0": "Oof! Watch where you're driving!",
    "hit_car_1": "Ugh, I need medical assistance!",
    "gawk_0": "Whoa! Did you see that crash?",
    "gawk_1": "Somebody call medical, that looked rough!",
    "witness_0": "Oh my god, call Security!",
    "witness_1": "Watch out! Run!",
    # Ambient coworker small talk (varied so nearby NPCs never echo each other)
    "chat_0": "Morning! Everything looking steady on your end?",
    "chat_1": "Hey, did you catch the shift turnover notes?",
    "chat_2": "Nice ocean breeze out here today.",
    "chat_3": "Unit 2 is running smooth. Knock on wood.",
    "chat_4": "Gotta grab coffee before the next walkdown.",
    "chat_5": "Quiet shift so far, hope it stays that way.",
}

# Role-specific lines (synthesized for all 12 profiles so any NPC of that role matches their exact voice!)
ROLE_LINES = {
    # Security & SAF Portal lines
    "sec_0": "Badge. Keep it visible at all times.",
    "sec_1": "Stay on the marked paths and out of restricted zones.",
    "sec_2": "No trouble on my shift. Understand?",
    "sec_engage": "Security! Stop right there! Hands up!",
    "saf_metal": "Hold on, you tripped the metal detector. Unequip metal items before passing through.",
    "saf_contraband": "Stop right there! Prohibited item detected at the portal! Step back now!",
    "saf_badge": "No badge detected. Equip your plant badge before entering the Protected Area.",
    "sec_contraband_sight": "Hey! What are you carrying there? Put that away and step back!",
    "arrest_takedown": "Stop resisting! Get on the ground right now!",
    "arrest_cuff": "Plant Security! Hands behind your back. You're under arrest, cuffs are going on.",
    "arrest_escort": "Move it. We're booking you into SAF Holding Cell One and logging your gear into property.",
    "arrest_cell_in": "Inside the cell. Hard hat, vest, and tools are logged at the desk. You're wearing detention orange until Security clears you.",
    "arrest_contraband": "Prohibited contraband has been confiscated and sealed into evidence. Stay behind those bars.",
    "arrest_coop": "Cooperation noted. I'll call the shift lieutenant and expedite your clearance check.",
    "arrest_wait": "Hang tight behind the bars. Your cell door unlocks as soon as your hold timer clears.",
    "arrest_bars": "Hey! Keep your hands off the bars. Clearance review is still processing.",
    "arrest_release": "Hold timer is up. Cuffs are coming off, your uniform and shift gear are back, and Cell One is unlocked. Keep your nose clean on plant grounds.",
    # Control Room / SRO
    "ro_0": "Boards are quiet. Unit 2 is holding one hundred percent power.",
    "ro_1": "Shift has been smooth so far. Knock on wood.",
    "ro_2": "Need something from the Shift Supervisor, or just touring?",
    "sro_0": "Make it quick, shift turnover is in twenty.",
    "sro_1": "If you're not on the access list, stay with your escort.",
    "sro_2": "Everything is in the green. Keep your head on a swivel.",
    # Field / Aux Operator
    "aux_0": "Just logging pump readings, watch the hose.",
    "aux_1": "Aux building is a maze the first dozen times.",
    "aux_2": "Heard that main feed pump bearing is running warm again.",
    # Maintenance
    "maint_0": "Work order is open. Tagout is hung, don't touch it.",
    "maint_1": "Seen a three-quarter wrench? Mine grew legs again.",
    "maint_2": "Careful, four-eighty volt bus behind that cabinet.",
    # Engineer
    "eng_0": "Did you see the feed pump vibration trend? Weird since Tuesday.",
    "eng_1": "Just walking down a calculation package.",
    "eng_2": "Nice weather out by the Pacific today, huh?",
    # Health Physicist
    "hp_0": "Frisk out when you leave the radiation control area. No exceptions.",
    "hp_1": "Stay behind the yellow rope. Dose rate is elevated.",
    "hp_2": "Got your dosimeter clipped on? Good.",
    # Firefighter
    "fire_0": "Fire watch. Hope nobody totals a car out on the road.",
    "fire_1": "Hydrant is tagged, use the next one down.",
    "fire_resp": "Fire brigade responding! Clear the area!",
    # Chemist
    "chem_0": "Pulling a secondary water sample. Don't bump the cart.",
    "chem_1": "Lab is right around the corner if you need results.",
    # Visitor
    "vis_0": "Man, pictures really don't do these domes justice.",
    "vis_1": "Hey there! Crazy big facility you guys got.",
}

ALL_LINES = {}
ALL_LINES.update(UNIVERSAL_LINES)
ALL_LINES.update(ROLE_LINES)


async def synth_one(sem, profile, line_id, text, tmp_dir, stats):
    out_wav = os.path.join(OUT_DIR, f"{profile}_{line_id}.wav")
    if os.path.exists(out_wav) and os.path.getsize(out_wav) > 2048:
        stats["skip"] += 1
        return
    voice_name, rate, pitch = VOICES[profile]
    mp3_path = os.path.join(tmp_dir, f"{profile}_{line_id}.mp3")
    async with sem:
        for attempt in range(3):
            try:
                comm = edge_tts.Communicate(text, voice_name, rate=rate, pitch=pitch)
                await comm.save(mp3_path)
                # Convert to 22050 Hz 16-bit mono PCM WAV with gentle trim + loudness normalize
                r = subprocess.run(
                    [
                        "ffmpeg", "-y", "-loglevel", "error",
                        "-i", mp3_path,
                        "-ac", "1", "-ar", "22050", "-sample_fmt", "s16",
                        "-af", "silenceremove=start_periods=1:start_threshold=-45dB:detection=peak",
                        out_wav,
                    ],
                    capture_output=True,
                )
                if r.returncode == 0 and os.path.exists(out_wav) and os.path.getsize(out_wav) > 1024:
                    stats["ok"] += 1
                    break
            except Exception as e:
                if attempt == 2:
                    stats["fail"] += 1
                    print(f"FAIL {profile}_{line_id}: {e}", flush=True)
                await asyncio.sleep(0.5 * (attempt + 1))
        if os.path.exists(mp3_path):
            try:
                os.remove(mp3_path)
            except OSError:
                pass
        done = stats["ok"] + stats["skip"] + stats["fail"]
        if done % 50 == 0:
            print(f"  progress: {done}/{stats['total']} (new={stats['ok']} skip={stats['skip']} fail={stats['fail']})", flush=True)


async def main():
    t0 = time.time()
    jobs = []
    for line_id, text in ALL_LINES.items():
        for prof in ALL_PROFILES:
            jobs.append((prof, line_id, text))
    stats = {"ok": 0, "skip": 0, "fail": 0, "total": len(jobs)}
    print(f"Generating {len(jobs)} natural neural voice clips across {len(ALL_PROFILES)} distinct human voices...", flush=True)
    sem = asyncio.Semaphore(14)
    with tempfile.TemporaryDirectory() as tmp_dir:
        await asyncio.gather(*(synth_one(sem, p, lid, txt, tmp_dir, stats) for (p, lid, txt) in jobs))
    manifest = {
        "profiles": ALL_PROFILES,
        "lines": ALL_LINES,
        "count": stats["ok"] + stats["skip"],
    }
    with open(os.path.join(OUT_DIR, "voice_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    print(f"Done in {time.time() - t0:.1f}s: new={stats['ok']} skip={stats['skip']} fail={stats['fail']}", flush=True)


if __name__ == "__main__":
    asyncio.run(main())
