"""Generate expressive, natural-sounding human speech clips for ALL Players and NPCs in PWR Sim.

Overhaul highlights:
- Uses Microsoft's modern V2 Multilingual & Conversational Neural voices (warm, human,
  natural cadence — eliminates old flat newsreader/robotic voices).
- Every line carries an emotional/contextual delivery profile (urgent_shout, panicked,
  angry_firm, radio_dispatch, authoritative_calm, casual_warm, tired_shift, pain_grunt)
  driving Edge TTS rate/pitch/volume AND FFmpeg studio vocal mastering (presence EQ,
  dynamic compression, or authentic Motorola walkie-talkie radio bandpass + squelch).
- Rich, varied human-written dialogue across every NPC role, arrest/detention stage,
  police pursuit/takedown, restricted zone escalation, AND full Player speech lines!
- Outputs 32000 Hz 16-bit mono PCM WAVs into tools/site-generator/audio/voices/
  with voice_manifest.json. Pass --rebuild to replace old robotic clips cleanly.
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

# 12 modern, warm, natural human voices (6 Male + 6 Female) — zero robotic V1 news voices!
# Player voices map to m0/m1/f0/f1 (Andrew/Brian/Ava/Emma Multilingual V2).
VOICES = {
    "m0": "en-US-AndrewMultilingualNeural",
    "m1": "en-US-BrianMultilingualNeural",
    "m2": "en-AU-WilliamMultilingualNeural",
    "m3": "en-US-SteffanNeural",
    "m4": "en-CA-LiamNeural",
    "m5": "en-GB-RyanNeural",
    "f0": "en-US-AvaMultilingualNeural",
    "f1": "en-US-EmmaMultilingualNeural",
    "f2": "en-GB-SoniaNeural",
    "f3": "en-IE-EmilyNeural",
    "f4": "en-AU-NatashaNeural",
    "f5": "en-US-JennyNeural",
}

ALL_PROFILES = list(VOICES.keys())
PLAYER_PROFILES = ["m0", "m1", "f0", "f1"]

# Contextual emotional delivery presets: (rate, pitch, volume, ffmpeg_af)
MOODS = {
    "casual_warm": (
        "+0%", "+0Hz", "+0%",
        "silenceremove=start_periods=1:start_threshold=-46dB:detection=peak,"
        "highpass=f=85,lowpass=f=11000,"
        "equalizer=f=220:width_type=o:width=1.2:g=1.5,"
        "equalizer=f=3200:width_type=o:width=1.4:g=2.0,"
        "acompressor=threshold=-19dB:ratio=2.4:attack=6:release=80,alimiter=limit=0.92",
    ),
    "authoritative_calm": (
        "-3%", "-2Hz", "+4%",
        "silenceremove=start_periods=1:start_threshold=-46dB:detection=peak,"
        "highpass=f=80,lowpass=f=10500,"
        "equalizer=f=190:width_type=o:width=1.2:g=3.0,"
        "equalizer=f=2800:width_type=o:width=1.3:g=2.8,"
        "acompressor=threshold=-17dB:ratio=3.0:attack=5:release=70,alimiter=limit=0.94",
    ),
    "angry_firm": (
        "+7%", "-2Hz", "+10%",
        "silenceremove=start_periods=1:start_threshold=-44dB:detection=peak,"
        "highpass=f=100,lowpass=f=11000,"
        "equalizer=f=260:width_type=o:width=1.2:g=2.8,"
        "equalizer=f=2600:width_type=o:width=1.3:g=4.0,"
        "acompressor=threshold=-15dB:ratio=3.8:attack=3:release=55,alimiter=limit=0.95",
    ),
    "urgent_shout": (
        "+13%", "+5Hz", "+16%",
        "silenceremove=start_periods=1:start_threshold=-42dB:detection=peak,"
        "highpass=f=125,lowpass=f=10500,"
        "equalizer=f=1800:width_type=o:width=1.4:g=4.5,"
        "equalizer=f=3400:width_type=o:width=1.3:g=3.5,"
        "acompressor=threshold=-14dB:ratio=4.5:attack=2:release=45,alimiter=limit=0.96",
    ),
    "panicked": (
        "+17%", "+8Hz", "+14%",
        "silenceremove=start_periods=1:start_threshold=-42dB:detection=peak,"
        "highpass=f=140,lowpass=f=11000,"
        "equalizer=f=2900:width_type=o:width=1.4:g=4.2,"
        "acompressor=threshold=-14dB:ratio=4.0:attack=2:release=45,alimiter=limit=0.96",
    ),
    "pain_grunt": (
        "+4%", "-4Hz", "+10%",
        "silenceremove=start_periods=1:start_threshold=-44dB:detection=peak,"
        "highpass=f=95,lowpass=f=9500,"
        "equalizer=f=320:width_type=o:width=1.2:g=3.0,"
        "acompressor=threshold=-15dB:ratio=3.5:attack=3:release=55,alimiter=limit=0.95",
    ),
    "radio_dispatch": (
        "+6%", "+0Hz", "+10%",
        "silenceremove=start_periods=1:start_threshold=-44dB:detection=peak,"
        "highpass=f=380,lowpass=f=3100,"
        "equalizer=f=1500:width_type=o:width=1.5:g=4.5,"
        "acompressor=threshold=-18dB:ratio=5.0:attack=2:release=40,alimiter=limit=0.90",
    ),
}

# Format: line_id -> (mood, spoken_text)
# Rich, natural, conversational phrasing with genuine variety across every situation!
UNIVERSAL_LINES = {
    # Physical bump reactions
    "bump_0": ("angry_firm", "Whoa—hey, watch where you're going!"),
    "bump_1": ("casual_warm", "Whoa, easy there! Plenty of sidewalk."),
    "bump_2": ("angry_firm", "Hey! Excuse you!"),
    "bump_3": ("casual_warm", "Careful, man—almost knocked my coffee right out of my hand."),
    "bump_4": ("angry_firm", "Watch it! Eyes up!"),
    "bump_5": ("casual_warm", "Oof—my bad, didn't see you coming."),
    # Sprint slam reactions
    "slam_0": ("urgent_shout", "Hey! Slow down—you almost flattened me!"),
    "slam_1": ("angry_firm", "Whoa, what is the fire?! Watch where you're running!"),
    "slam_2": ("angry_firm", "Seriously?! Look where you're going, man!"),
    "slam_3": ("urgent_shout", "Hey! No running on the deck, come on!"),
    # Personal space / staring
    "space_0": ("casual_warm", "Uh... can I help you with something?"),
    "space_1": ("angry_firm", "You're standing a little close there, pal."),
    "space_2": ("casual_warm", "Need directions, or are we just having a staring contest?"),
    # Climbing on vehicle / horn / rain
    "climb_0": ("urgent_shout", "Hey! Get off that vehicle right now!"),
    "climb_1": ("angry_firm", "Are you kidding me? Off the hood!"),
    "horn_0": ("angry_firm", "Alright, alright, I'm moving—lay off the horn!"),
    "horn_1": ("casual_warm", "Okay, okay, I hear you! Crossing now."),
    "rain_0": ("casual_warm", "Great... rain on my shift. Better head inside."),
    "rain_1": ("casual_warm", "Ugh, coastal drizzle again. Time to grab a rain shell."),
    # Antagonize / warn / fight / flee / calm / follow
    "warn_0": ("angry_firm", "Excuse me? What's your problem, pal?"),
    "warn_1": ("angry_firm", "Hey, back off before I call Plant Security over here."),
    "warn_2": ("angry_firm", "Whoa, take it easy—just keep walking."),
    "warn_3": ("angry_firm", "Don't start something you can't finish, alright?"),
    "fight_0": ("urgent_shout", "Alright, that's it! You asked for it!"),
    "fight_1": ("urgent_shout", "Oh, you wanna go?! Step up then!"),
    "fight_2": ("urgent_shout", "Bad mistake, pal!"),
    "flee_0": ("panicked", "Whoa—stay away from me!"),
    "flee_1": ("panicked", "Security! Somebody help, over here!"),
    "flee_2": ("panicked", "Back off! I'm calling the shift guard!"),
    "calm_0": ("casual_warm", "Alright, look, let's just keep it professional."),
    "follow_0": ("casual_warm", "You still hanging around? I've actually got rounds to finish."),
    "follow_1": ("casual_warm", "Nice chatting, but my supervisor's gonna wonder where I went."),
    "follow_2": ("casual_warm", "Hey, shouldn't you be at your post?"),
    # Hijack / car impact / crash / fire witness
    "hijack_0": ("panicked", "Hey! What are you doing?! Get out of my car!"),
    "hijack_1": ("panicked", "Stop! Somebody help—they're stealing my car!"),
    "hijack_2": ("urgent_shout", "Get your hands off me! Security!"),
    "hit_car_0": ("pain_grunt", "Ugh! Watch where you're driving, maniac!"),
    "hit_car_1": ("pain_grunt", "Ah—ugh! Somebody call medical!"),
    "hit_car_2": ("pain_grunt", "Damn it—my leg! Call an ambulance!"),
    "gawk_0": ("panicked", "Whoa! Did you just see that wreck?!"),
    "gawk_1": ("urgent_shout", "Somebody call fire and medical—that looked bad!"),
    "gawk_2": ("panicked", "Holy cow, is everyone okay in there?!"),
    "witness_0": ("panicked", "Oh my god—call Security right now!"),
    "witness_1": ("panicked", "Watch out! Everybody get back!"),
    "witness_2": ("panicked", "Clear out! It's gonna blow—run!"),
    # Ambient coworker small talk (rich natural variety)
    "chat_0": ("casual_warm", "Morning! Everything holding steady on your end?"),
    "chat_1": ("casual_warm", "Hey, did you get a chance to read the shift turnover notes?"),
    "chat_2": ("casual_warm", "Man, nice Pacific breeze coming over the seawall today."),
    "chat_3": ("casual_warm", "Unit Two's humming right along. Knock on wood."),
    "chat_4": ("casual_warm", "I definitely need another coffee before the next walkdown."),
    "chat_5": ("casual_warm", "Quiet shift so far—fingers crossed it stays that way."),
    "chat_6": ("casual_warm", "Traffic on I-5 was backed up all the way to San Clemente this morning."),
    "chat_7": ("casual_warm", "Did maintenance finish that condensate pump tagout yet?"),
}

# Security, Arrest, Detention, Police Pursuit, Restricted Zones & Plant Roles
ROLE_LINES = {
    # Security general & SAF portals
    "sec_0": ("authoritative_calm", "Keep your plant badge visible above the waist at all times."),
    "sec_1": ("authoritative_calm", "Stick to the marked walkways and stay clear of vital areas."),
    "sec_2": ("authoritative_calm", "Everything's quiet on my post. Let's keep it that way."),
    "sec_3": ("radio_dispatch", "Central Alarm Station, Post Two—perimeter is clear, normal shift traffic."),
    "saf_metal": ("authoritative_calm", "Hold up—you tripped the metal detector. Step back and clear any metal items first."),
    "saf_contraband": ("urgent_shout", "Stop right there! Prohibited item flagged on the scanner! Step back from the portal NOW!"),
    "saf_badge": ("authoritative_calm", "No valid badge detected. Swipe your plant credentials before entering the Protected Area."),
    "sec_contraband_sight": ("urgent_shout", "Hey! Drop whatever you're holding and step back—right now!"),

    # Security engage / arrest takedown / cuffing / escort / cell / clearance / release (VARIED!)
    "sec_engage_0": ("urgent_shout", "Plant Security! Stop right there! Hands up!"),
    "sec_engage_1": ("urgent_shout", "Freeze! Security! Do not move another inch!"),
    "sec_engage_2": ("urgent_shout", "Hey! Stop running! Hands where I can see 'em!"),
    "sec_engage_3": ("radio_dispatch", "All units, suspect fleeing on foot inside the Protected Area—moving to intercept!"),

    "arrest_takedown_0": ("urgent_shout", "Stop resisting! Get on the ground, NOW!"),
    "arrest_takedown_1": ("urgent_shout", "Down! Stay down—hands behind your back!"),
    "arrest_takedown_2": ("urgent_shout", "Quit fighting it! You're done—on the ground!"),

    "arrest_cuff_0": ("authoritative_calm", "Hands behind your back. You're under arrest—cuffs are going on."),
    "arrest_cuff_1": ("authoritative_calm", "Alright, take a breath. Cuffs are locked. You're coming with me to Security."),
    "arrest_cuff_2": ("angry_firm", "Stay still while I secure these cuffs. You're detained under site security authority."),

    "arrest_escort_0": ("authoritative_calm", "On your feet. We're booking you into SAF Holding Cell One."),
    "arrest_escort_1": ("authoritative_calm", "Walk with me. We're logging your gear at the detention desk."),
    "arrest_escort_2": ("angry_firm", "Let's go, move it. Holding Cell One until the shift lieutenant clears you."),

    "arrest_cell_in_0": ("authoritative_calm", "Step inside. Your gear's logged at the desk—sit tight while I run your clearance."),
    "arrest_cell_in_1": ("authoritative_calm", "Alright, inside the cell. I'm pulling up your badge record on the terminal now."),
    "arrest_contraband": ("angry_firm", "Prohibited items have been bagged into evidence. Stay behind the bars."),

    "arrest_computer_0": ("authoritative_calm", "Hold on... pulling your access logs on the SAF workstation now."),
    "arrest_computer_1": ("authoritative_calm", "Alright, sending the incident report to the shift supervisor. Give me a second."),

    "arrest_coop_0": ("authoritative_calm", "Appreciate you cooperating. I'll expedite your clearance check with the lieutenant."),
    "arrest_coop_1": ("casual_warm", "Good call staying calm. Let me push your release form through early."),

    "arrest_wait_0": ("authoritative_calm", "Hang tight. As soon as this terminal clears your hold, I'll come unlock the door."),
    "arrest_wait_1": ("authoritative_calm", "Almost done verifying your badge—just a few more seconds."),

    "arrest_bars_0": ("angry_firm", "Hey! Back off the bars—knock it off while I finish your paperwork."),
    "arrest_bars_1": ("angry_firm", "Keep your hands off the gate unless you want extra time on that hold."),

    "arrest_release_0": ("authoritative_calm", "Alright, your clearance just came through. Let me unlock Cell One and get those cuffs off."),
    "arrest_release_1": ("casual_warm", "Hold timer's up—you're cleared. Gear's back on your belt, now keep your nose clean out there."),
    "arrest_release_2": ("authoritative_calm", "Unlocking the cell now. Stay out of trouble on plant grounds, alright?"),

    # Police Vehicle Pursuit & Takedown Radio/Loudspeaker Calls
    "police_chase_0": ("radio_dispatch", "Dispatch, Unit Four in pursuit of a fleeing vehicle on plant grounds—lights and sirens active!"),
    "police_chase_1": ("urgent_shout", "Driver! Pull over immediately and shut off the engine!"),
    "police_chase_2": ("urgent_shout", "Security Police! Stop the vehicle right now—you have nowhere to go!"),
    "police_pit_0": ("radio_dispatch", "Suspect failing to yield—cleared for PIT maneuver, moving to rear quarter!"),
    "police_pit_1": ("urgent_shout", "Ending this chase now—brace for contact!"),
    "police_dismount_0": ("urgent_shout", "Out of the vehicle! Step out with your hands up—NOW!"),
    "police_dismount_1": ("urgent_shout", "Engine off! Exit the car slowly and get on the ground!"),

    # Restricted Zone Access Control Escalation
    "zone_warn_0": ("authoritative_calm", "Hold on—this is a restricted Vital Area. You don't have clearance to be back here."),
    "zone_warn_1": ("authoritative_calm", "Excuse me, your badge doesn't clear this zone. Please turn around and exit."),
    "zone_final_0": ("angry_firm", "Final warning! Leave this restricted area immediately or Security is detaining you!"),
    "zone_final_1": ("urgent_shout", "You're trespassing in a vital nuclear area! Turn around NOW!"),
    "zone_dispatch_0": ("radio_dispatch", "CAS, unauthorized personnel inside a restricted vital zone—requesting immediate security response!"),

    # Control Room / SRO
    "ro_0": ("casual_warm", "Boards are clean—Unit Two's sitting steady at a hundred percent thermal."),
    "ro_1": ("casual_warm", "Pressurizer level and steam generator pressure are right on the money today."),
    "ro_2": ("casual_warm", "Hey, need something from the desk, or just checking the boards?"),
    "ro_3": ("casual_warm", "Nice smooth run so far. Love a shift with zero annunciators lit."),
    "sro_0": ("authoritative_calm", "Make it quick—shift turnover briefing starts in twenty minutes."),
    "sro_1": ("authoritative_calm", "If you aren't on the vital access list, stay right with your escort."),
    "sro_2": ("casual_warm", "Everything's in the green across both units. Keep your head on a swivel."),
    "sro_3": ("authoritative_calm", "All surveillance tests are logged. Let me know if anything trends off-normal."),

    # Field / Aux Operator
    "aux_0": ("casual_warm", "Just logging charging pump suction pressure—watch your step by the hose."),
    "aux_1": ("casual_warm", "The Aux Building feels like a concrete maze your first dozen shifts."),
    "aux_2": ("casual_warm", "Main feed pump bearing's running a couple degrees warm—keeping an eye on it."),
    "aux_3": ("casual_warm", "Halfway through my turbine-deck rounds. Man, it's loud down there."),

    # Maintenance
    "maint_0": ("authoritative_calm", "Work order's open and the red tagout's hung—don't touch that breaker."),
    "maint_1": ("casual_warm", "Hey, you happen to see a three-quarter wrench? Mine grew legs again."),
    "maint_2": ("angry_firm", "Heads up—live four-eighty volt bus right behind that cabinet."),
    "maint_3": ("casual_warm", "Just torquing these flange bolts to spec, then I can finally sign off."),

    # Engineer
    "eng_0": ("casual_warm", "You see that feed-pump vibration trend? Been creeping up since Tuesday."),
    "eng_1": ("casual_warm", "Just walking down a piping calc package before the afternoon review."),
    "eng_2": ("casual_warm", "Can't beat working right on the Pacific coast on a clear day like this."),
    "eng_3": ("casual_warm", "Checking the switchyard transformer oil temps—all looking solid."),

    # Health Physicist / RP
    "hp_0": ("authoritative_calm", "Make sure you frisk out at the portal monitor when leaving the RCA. No exceptions."),
    "hp_1": ("angry_firm", "Stay behind the yellow boundary rope—dose rate's elevated near that line."),
    "hp_2": ("casual_warm", "Got your electronic dosimeter clipped on? Good, you're set."),
    "hp_3": ("casual_warm", "Survey reads zero point zero eight millirem per hour—smear test came back clean."),

    # Firefighter
    "fire_0": ("casual_warm", "Fire watch today. Hoping nobody totals a car out on the access road."),
    "fire_1": ("authoritative_calm", "Hydrant pressure checked out at one-thirty-five psi—fire main's ready."),
    "fire_resp_0": ("urgent_shout", "Fire brigade responding! Clear the roadway right now!"),
    "fire_resp_1": ("urgent_shout", "Everybody back up—give the fire crew room to work!"),
    "fire_out": ("casual_warm", "Fire's out! Scene's safe, just watch out for that hot hood."),

    # Chemist
    "chem_0": ("casual_warm", "Pulling a secondary water sample—careful not to bump the cart."),
    "chem_1": ("casual_warm", "Sample came back right on spec—pH nine point two, conductivity clean."),
    "chem_2": ("casual_warm", "Lab's just down the corridor if you need the boron concentration sheet."),

    # Visitor
    "vis_0": ("casual_warm", "Man, photos really don't do these containment domes justice!"),
    "vis_1": ("casual_warm", "Hey there! You guys run one heck of an impressive facility out here."),
    "vis_2": ("casual_warm", "Awesome view of the ocean right past the turbine hall!"),
}

# Player Speech Lines (synthesized for PLAYER_PROFILES: m0, m1, f0, f1)
PLAYER_LINES = {
    "p_greet_0": ("casual_warm", "Hey, how's the shift going?"),
    "p_greet_1": ("casual_warm", "Morning! Everything looking steady over here?"),
    "p_greet_2": ("casual_warm", "Hey there—staying busy today?"),
    "p_greet_3": ("casual_warm", "Quick question—how are things running on your end?"),
    "p_greet_4": ("casual_warm", "Hey, good seeing you. Quiet shift so far?"),
    "p_taunt_0": ("angry_firm", "Hey—get out of my way, pal."),
    "p_taunt_1": ("angry_firm", "What are you looking at?"),
    "p_taunt_2": ("angry_firm", "Seriously? Move it before I move you."),
    "p_taunt_3": ("angry_firm", "You got a problem or something?"),
    "p_taunt_4": ("angry_firm", "Nice hard hat, genius—now step aside."),
    "p_hijack_0": ("urgent_shout", "Out of the car! Now!"),
    "p_hijack_1": ("urgent_shout", "Sorry, I need this—get out!"),
    "p_hijack_2": ("urgent_shout", "Move! Step out of the vehicle!"),
    "p_arrest_coop_0": ("casual_warm", "Alright, alright, I'm cooperating—take it easy."),
    "p_arrest_coop_1": ("casual_warm", "Hey, I'm not fighting it. How long till you clear me?"),
    "p_arrest_protest_0": ("angry_firm", "Come on, man—let me out of here already!"),
    "p_arrest_protest_1": ("angry_firm", "Hey! How much longer am I supposed to sit in this cell?!"),
    "p_hurt_0": ("pain_grunt", "Ugh—damn it!"),
    "p_hurt_1": ("pain_grunt", "Ah! Watch it!"),
    "p_hurt_2": ("pain_grunt", "Oof—that hurt."),
}

ALL_NPC_LINES = {}
ALL_NPC_LINES.update(UNIVERSAL_LINES)
ALL_NPC_LINES.update(ROLE_LINES)


async def synth_one(sem, profile, line_id, mood, text, tmp_dir, stats, force=False):
    out_wav = os.path.join(OUT_DIR, f"{profile}_{line_id}.wav")
    if not force and os.path.exists(out_wav) and os.path.getsize(out_wav) > 2048:
        stats["skip"] += 1
        return
    voice_name = VOICES[profile]
    rate, pitch, volume, af_chain = MOODS[mood]
    mp3_path = os.path.join(tmp_dir, f"{profile}_{line_id}.mp3")
    async with sem:
        for attempt in range(3):
            try:
                comm = edge_tts.Communicate(text, voice_name, rate=rate, pitch=pitch, volume=volume)
                await comm.save(mp3_path)
                r = subprocess.run(
                    [
                        "ffmpeg", "-y", "-loglevel", "error",
                        "-i", mp3_path,
                        "-ac", "1", "-ar", "32000", "-sample_fmt", "s16",
                        "-af", af_chain,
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
                await asyncio.sleep(0.4 * (attempt + 1))
        if os.path.exists(mp3_path):
            try:
                os.remove(mp3_path)
            except OSError:
                pass
        done = stats["ok"] + stats["skip"] + stats["fail"]
        if done % 80 == 0 or done == stats["total"]:
            print(f"  voices: {done}/{stats['total']} (new={stats['ok']} skip={stats['skip']} fail={stats['fail']})", flush=True)


async def main():
    force = "--rebuild" in sys.argv
    t0 = time.time()
    jobs = []
    # Core 6 expressive profiles (3M + 3F) get EVERY line; remaining 6 get universal + key lines,
    # OR all 12 profiles get every NPC line so every NPC in the world has 100% coverage!
    for line_id, (mood, text) in ALL_NPC_LINES.items():
        for prof in ALL_PROFILES:
            jobs.append((prof, line_id, mood, text))
    for line_id, (mood, text) in PLAYER_LINES.items():
        for prof in PLAYER_PROFILES:
            jobs.append((prof, line_id, mood, text))

    stats = {"ok": 0, "skip": 0, "fail": 0, "total": len(jobs)}
    print(f"Generating {len(jobs)} expressive human voice clips ({len(ALL_NPC_LINES)} NPC + {len(PLAYER_LINES)} player lines, force={force})...", flush=True)
    sem = asyncio.Semaphore(20)
    with tempfile.TemporaryDirectory() as tmp_dir:
        await asyncio.gather(*(synth_one(sem, p, lid, m, txt, tmp_dir, stats, force=force) for (p, lid, m, txt) in jobs))

    manifest = {
        "version": 2,
        "profiles": ALL_PROFILES,
        "player_profiles": PLAYER_PROFILES,
        "npc_lines": {k: {"mood": m, "text": txt} for k, (m, txt) in ALL_NPC_LINES.items()},
        "player_lines": {k: {"mood": m, "text": txt} for k, (m, txt) in PLAYER_LINES.items()},
        "count": stats["ok"] + stats["skip"],
    }
    with open(os.path.join(OUT_DIR, "voice_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    print(f"Done in {time.time() - t0:.1f}s: new={stats['ok']} skip={stats['skip']} fail={stats['fail']}", flush=True)


if __name__ == "__main__":
    asyncio.run(main())
