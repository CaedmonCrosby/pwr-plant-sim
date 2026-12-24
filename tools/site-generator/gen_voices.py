"""Generate natural, expressive, varied Microsoft Neural human voice clips for PWRSite players & NPCs.

Outputs 44100 Hz 16-bit mono PCM WAV files into tools/site-generator/audio/voices/
named <profile>_<line_id>.wav (e.g. m0_bump_0.wav, f3_ro_1.wav, m2_plr_greet_0.wav)
and voice_manifest.json.

Key quality rules:
- Uses newest MultilingualNeural & top conversational Neural voices (16 distinct speakers: m0..m7, f0..f7)
- Zero pitch shifting (+0Hz) so neural formants stay 100% natural and never sound robotic
- Emotion-matched speaking rates (urgent lines faster, casual lines relaxed)
- 44100 Hz PCM with gentle voice mastering (high-pass, warmth, loudness norm, soft fade)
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

# 16 genuinely distinct natural human voices (8 Male + 8 Female)
# Prioritizing MultilingualNeural models for the most natural conversational prosody.
# Format: profile_id -> (edge_tts_voice_name, base_rate_offset_pct)
VOICES = {
    "m0": ("en-US-AndrewMultilingualNeural",  0),
    "m1": ("en-US-BrianMultilingualNeural",   1),
    "m2": ("en-US-SteffanNeural",            -1),
    "m3": ("en-US-ChristopherNeural",        -2),
    "m4": ("en-US-GuyNeural",                 2),
    "m5": ("en-CA-LiamNeural",                0),
    "m6": ("en-AU-WilliamMultilingualNeural", 0),
    "m7": ("en-US-EricNeural",               -1),
    "f0": ("en-US-AvaMultilingualNeural",     0),
    "f1": ("en-US-EmmaMultilingualNeural",    1),
    "f2": ("en-US-AriaNeural",                0),
    "f3": ("en-US-JennyNeural",               1),
    "f4": ("en-US-MichelleNeural",           -1),
    "f5": ("en-CA-ClaraNeural",               0),
    "f6": ("en-AU-NatashaNeural",             0),
    "f7": ("en-GB-HollieNeural",              0),
}

ALL_PROFILES = list(VOICES.keys())

# Emotion-based speaking rate offsets (added to voice base_rate_offset_pct)
# Keeps urgent lines crisp and energetic, casual lines relaxed and natural.
URGENT_PREFIXES = (
    "slam_", "fight_", "flee_", "hijack_", "hit_car_", "witness_",
    "sec_engage", "saf_contraband", "sec_contraband_sight",
    "arrest_takedown", "fire_resp", "plr_hurt_", "plr_bars_",
)
FIRM_PREFIXES = (
    "bump_", "warn_", "climb_", "horn_", "saf_metal", "saf_badge",
    "arrest_cuff", "arrest_escort", "arrest_bars", "plr_taunt_", "plr_arrest_",
)


def rate_for_line(profile: str, line_id: str) -> str:
    base = VOICES[profile][1]
    if any(line_id.startswith(p) for p in URGENT_PREFIXES):
        delta = 7
    elif any(line_id.startswith(p) for p in FIRM_PREFIXES):
        delta = 3
    else:
        delta = 0
    total = max(-10, min(14, base + delta))
    return f"{total:+d}%"


# ============================================================================
# UNIVERSAL NPC LINES (natural, conversational, varied)
# ============================================================================
UNIVERSAL_LINES = {
    # Physical bump / run-into reactions (10)
    "bump_0": "Whoa, hey—watch where you're going!",
    "bump_1": "Oh, excuse me!",
    "bump_2": "Easy there, plenty of room on the walkway.",
    "bump_3": "Careful! Almost knocked me right over.",
    "bump_4": "Hey, watch it!",
    "bump_5": "Oof—pardon you.",
    "bump_6": "Whoa, heads up! Almost spilled my coffee.",
    "bump_7": "Easy, easy—didn't see me standing here?",
    "bump_8": "Hey now, look up when you're walking.",
    "bump_9": "Jeez, a little warning next time, huh?",

    # Sprint slam reactions (6)
    "slam_0": "Hey! Slow down, you almost flattened me!",
    "slam_1": "Whoa! What's the rush? Watch where you're going!",
    "slam_2": "Are you kidding me? No running on the deck!",
    "slam_3": "Oof! Take it easy—you're gonna hurt somebody!",
    "slam_4": "Jesus! Look where you're sprinting!",
    "slam_5": "Hey! This isn't a racetrack—slow down!",

    # Personal space / staring (6)
    "space_0": "Uh... can I help you with something?",
    "space_1": "You're standing a little close there, pal.",
    "space_2": "Need something, or are you just staring?",
    "space_3": "Hey, mind giving me a little breathing room?",
    "space_4": "Everything alright? You're kinda in my bubble.",
    "space_5": "Can I point you somewhere, or...?",

    # Climbing on vehicles (4)
    "climb_0": "Hey! Get off that vehicle!",
    "climb_1": "Whoa, what are you doing? Get down from there!",
    "climb_2": "Hey, that's plant property—get off the hood!",
    "climb_3": "Are you serious right now? Off the car!",

    # Horn reactions (5)
    "horn_0": "Alright, alright, I'm moving!",
    "horn_1": "Easy on the horn, I hear you!",
    "horn_2": "Okay, okay, stepping aside!",
    "horn_3": "Jeez, lay off the horn already!",
    "horn_4": "Relax, I'm getting out of your way!",

    # Rain reactions (4)
    "rain_0": "Great, rain on my shift. Better get moving.",
    "rain_1": "Of course it starts pouring right when I step outside.",
    "rain_2": "Man, I left my rain jacket in my locker.",
    "rain_3": "Wet walkways—gotta watch my footing out here.",

    # Antagonize / warn / fight / flee / calm (varied)
    "warn_0": "Excuse me? What's your problem?",
    "warn_1": "Hey, back off before I call Security.",
    "warn_2": "Whoa, easy! Just keep walking, alright?",
    "warn_3": "Don't start with me today, I'm not in the mood.",
    "warn_4": "You really want to do this on plant grounds? Walk away.",
    "warn_5": "Watch your mouth, pal. Keep it moving.",

    "fight_0": "Alright, that's enough! Step up!",
    "fight_1": "You asked for it!",
    "fight_2": "Okay, now you've crossed the line!",
    "fight_3": "That's it—let's go!",
    "fight_4": "You're not talking to me like that!",

    "flee_0": "Whoa, leave me alone!",
    "flee_1": "Security! Somebody help!",
    "flee_2": "Hey, get away from me!",
    "flee_3": "I don't want any trouble—stay back!",
    "flee_4": "Somebody call Security right now!",

    "calm_0": "Alright, alright... just keep it professional next time.",
    "calm_1": "Okay, we're good. Just take a breath, alright?",
    "calm_2": "Fair enough. Let's just forget it and get back to work.",
    "calm_3": "Yeah, okay—no harm done. Have a good shift.",

    # Following / lingering (6)
    "follow_0": "You still hanging around? I've got work to do.",
    "follow_1": "Nice chatting, but my supervisor's watching.",
    "follow_2": "Do you have somewhere you need to be?",
    "follow_3": "Hey, I've gotta get back to my rounds.",
    "follow_4": "Anything else, or are we all set?",
    "follow_5": "I'd love to chat, but the checklist isn't gonna sign itself.",

    # Vehicle hijack / impact / crash / fire witness
    "hijack_0": "Hey! What are you doing? Get off me!",
    "hijack_1": "Stop! Help, someone's taking my car!",
    "hijack_2": "Whoa, get out of my vehicle! Security!",
    "hijack_3": "Are you crazy?! That's my car!",

    "hit_car_0": "Oof! Watch where you're driving!",
    "hit_car_1": "Hey! You almost ran me over!",
    "hit_car_2": "Ugh... somebody call medical!",
    "hit_car_3": "Agh! I'm hit—I need medical assistance!",

    "gawk_0": "Whoa! Did you see that crash?",
    "gawk_1": "Somebody call medical, that looked rough!",
    "gawk_2": "Holy cow, is everyone okay over there?",
    "gawk_3": "Man, that's gonna be a mountain of paperwork.",
    "gawk_4": "Jeez, I hope nobody got hurt in that.",

    "witness_0": "Oh my god—call Security!",
    "witness_1": "Watch out! Clear the area!",
    "witness_2": "Whoa, get back! Move, move!",
    "witness_3": "Hey! Somebody get Security over here right now!",
    "witness_4": "Stay back! It's not safe over there!",

    # Ambient coworker small talk (12)
    "chat_0": "Morning! Everything looking steady on your end?",
    "chat_1": "Hey, did you catch the shift turnover notes?",
    "chat_2": "Nice ocean breeze coming off the Pacific today.",
    "chat_3": "Unit 2's running smooth. Knock on wood.",
    "chat_4": "Gotta grab some coffee before the next walkdown.",
    "chat_5": "Quiet shift so far—hope it stays that way.",
    "chat_6": "How's the afternoon treating you?",
    "chat_7": "Traffic on I-5 was brutal coming in this morning.",
    "chat_8": "Can't beat this coastal weather, honestly.",
    "chat_9": "You heading over to the turbine deck later?",
    "chat_10": "Almost halfway through the shift—hanging in there.",
    "chat_11": "Hey, good seeing you. Stay safe out there.",
}

# ============================================================================
# ROLE-SPECIFIC NPC LINES (6 greetings per role + 3 variants per security/detention event)
# ============================================================================
ROLE_LINES = {
    # Security & SAF Portal lines
    "sec_0": "Badge check. Keep it visible above the waist at all times.",
    "sec_1": "Stay on the marked paths and out of restricted zones, alright?",
    "sec_2": "Keep it smooth on my shift. We good?",
    "sec_3": "Afternoon. Everything quiet on your side of the yard?",
    "sec_4": "Just making my rounds. Let me know if you see anything unusual.",
    "sec_5": "Remember to badge out when you leave the Protected Area.",

    "sec_engage_0": "Security! Stop right there! Hands where I can see 'em!",
    "sec_engage_1": "Plant Security! Freeze! Don't move a muscle!",
    "sec_engage_2": "Hey! Stop right there! Hands up now!",

    "saf_metal_0": "Hold up—you tripped the metal detector. Drop any metal items before stepping through.",
    "saf_metal_1": "Whoa, portal just beeped on you. Unequip your metal gear and try again.",
    "saf_metal_2": "Step back for a sec—metal detector went off. Empty your pockets first.",

    "saf_contraband_0": "Whoa—stop right there! Prohibited item flagged at the portal! Step back now!",
    "saf_contraband_1": "Hold it! That's contraband on the scanner—back away from the portal immediately!",
    "saf_contraband_2": "Security alert! Prohibited item detected—hands up and step back!",

    "saf_badge_0": "No badge showing. Clip on your plant badge before entering the Protected Area.",
    "saf_badge_1": "Hold on—I need to see a valid plant badge before you can pass through.",
    "saf_badge_2": "Can't let you in without a badge. Equip it first, then step through.",

    "sec_contraband_sight_0": "Hey! What are you carrying there? Put it down and step back!",
    "sec_contraband_sight_1": "Whoa, hold it! You can't have that on plant grounds—drop it now!",
    "sec_contraband_sight_2": "Security! Put that away right now and keep your hands visible!",

    "arrest_takedown_0": "Stop resisting! Get on the ground right now!",
    "arrest_takedown_1": "Down! On the ground—don't make this harder than it has to be!",
    "arrest_takedown_2": "Stop fighting me! Hands behind your back, now!",

    "arrest_cuff_0": "Plant Security. Hands behind your back—you're under arrest, cuffs are going on.",
    "arrest_cuff_1": "Alright, stay still. Cuffs are going on—you're being detained by Plant Security.",
    "arrest_cuff_2": "Don't move. You're under arrest—let's get these cuffs on and head to SAF.",

    "arrest_escort_0": "Let's go. We're booking you into Holding Cell One and logging your gear at the desk.",
    "arrest_escort_1": "Move it—straight to SAF Holding Cell One. Your gear's getting logged into property.",
    "arrest_escort_2": "Come on, walk with me. We're getting you booked into Cell One.",

    "arrest_cell_in_0": "Alright, step inside. Your hard hat and gear are logged at the desk—you're in orange till Security clears you.",
    "arrest_cell_1": "In you go. Everything from your belt is logged at property—sit tight until clearance comes through.",
    "arrest_cell_2": "Inside Cell One. You're in detention orange for now while we run your clearance review.",

    "arrest_contraband_0": "Your contraband's been confiscated and sealed into evidence. Stay behind those bars.",
    "arrest_contraband_1": "That prohibited item is locked in evidence now. Sit tight—you're not going anywhere yet.",
    "arrest_contraband_2": "Contraband's logged and sealed. Stay put until the shift lieutenant reviews this.",

    "arrest_coop_0": "Appreciate you keeping it calm. I'll radio the shift lieutenant and see if we can speed this up.",
    "arrest_coop_1": "Good—cooperation helps. I'll note it on the log and call the lieutenant now.",
    "arrest_coop_2": "Thanks for not making a scene. I'll put in a word to expedite your clearance.",

    "arrest_wait_0": "Hang tight behind the bars. Your door unlocks as soon as the hold timer clears.",
    "arrest_wait_1": "Just give it a minute—once your hold timer's up, I'll get you out of there.",
    "arrest_wait_2": "Still waiting on clearance to finish. Sit tight, won't be long now.",

    "arrest_bars_0": "Hey! Hands off the bars. Clearance review's still processing.",
    "arrest_bars_1": "Knock it off—rattling the bars isn't gonna make this go any faster.",
    "arrest_bars_2": "Easy on the bars, pal. Step back and wait for the timer.",

    "arrest_release_0": "Alright, hold timer's up. Cuffs are off, your gear's back, and Cell One is unlocked. Keep your nose clean.",
    "arrest_release_1": "You're cleared. Here's your uniform and shift gear back—stay out of trouble out there.",
    "arrest_release_2": "Door's open, you're free to go. Don't make me book you in here again, alright?",

    # Control Room Operator (6)
    "ro_0": "Boards are quiet. Unit 2's holding steady at a hundred percent.",
    "ro_1": "Shift's been smooth so far. Knock on wood.",
    "ro_2": "Need something from the Shift Supervisor, or just passing through?",
    "ro_3": "Pressurizer level's right on the money today.",
    "ro_4": "Just keeping an eye on the steam generator trends—everything's green.",
    "ro_5": "Quiet control room is a happy control room, that's what I always say.",

    # Shift Supervisor / SRO (6)
    "sro_0": "Make it quick—shift turnover's in twenty minutes.",
    "sro_1": "If you're not on the access list, stay with your escort.",
    "sro_2": "Everything's in the green. Keep your head on a swivel.",
    "sro_3": "We've got a surveillance test coming up, so keep the noise down.",
    "sro_4": "Good to see you. Let me know if anything looks off out in the yard.",
    "sro_5": "Stay sharp out there—zero-event shift is the goal.",

    # Field / Aux Operator (6)
    "aux_0": "Just logging pump readings—watch the hose.",
    "aux_1": "Aux building's a maze the first dozen times you walk it.",
    "aux_2": "Heard that main feed pump bearing's running warm again.",
    "aux_3": "Got about forty gauges left on this round.",
    "aux_4": "Valve lineup's done—finally time for a breather.",
    "aux_5": "Watch your step by the sump, floor's a little slick.",

    # Maintenance (6)
    "maint_0": "Work order's open and tagout's hung—don't touch it.",
    "maint_1": "Seen a three-quarter wrench? Mine grew legs again.",
    "maint_2": "Careful—four-eighty volt bus right behind that cabinet.",
    "maint_3": "Replacing a packing gland on pump Bravo. Fun afternoon.",
    "maint_4": "Always double-check your clearances before you turn a bolt.",
    "maint_5": "Shop's backed up this week, but we're getting through it.",

    # Engineer (6)
    "eng_0": "Did you see the feed-pump vibration trend? Been weird since Tuesday.",
    "eng_1": "Just walking down a calculation package.",
    "eng_2": "Nice weather out by the Pacific today, huh?",
    "eng_3": "Trying to track down a tiny pressure drop on the secondary side.",
    "eng_4": "Nothing beats actually seeing the hardware instead of staring at spreadsheets.",
    "eng_5": "Got a design review at three—wish me luck.",

    # Health Physicist (6)
    "hp_0": "Frisk out when you leave the radiation control area. No exceptions.",
    "hp_1": "Stay behind the yellow rope—dose rate's elevated over there.",
    "hp_2": "Got your dosimeter clipped on? Good.",
    "hp_3": "Just running a routine smear survey. Everything's clean so far.",
    "hp_4": "Remember ALARA—time, distance, shielding.",
    "hp_5": "Holler if your electronic dosimeter chirps at you.",

    # Firefighter (6 + 3 fire response)
    "fire_0": "Fire watch. Hope nobody totals a car out on the road today.",
    "fire_1": "That hydrant's tagged out—use the next one down.",
    "fire_2": "Checking extinguishers on this level. All pressure gauges look good.",
    "fire_3": "Boring day for the fire brigade is the best kind of day.",
    "fire_4": "Keep those fire doors latched, alright?",
    "fire_5": "Stay safe out there—call us the second you smell smoke.",

    "fire_resp_0": "Fire brigade responding! Clear the area!",
    "fire_resp_1": "Make way! Fire team coming through—stand back!",
    "fire_resp_2": "Fire response! Everybody get clear right now!",

    # Chemist (6)
    "chem_0": "Pulling a secondary water sample. Don't bump the cart.",
    "chem_1": "Lab's right around the corner if you need results.",
    "chem_2": "Boron concentration's right where we want it.",
    "chem_3": "Conductivity looks super clean on Unit 2 today.",
    "chem_4": "Careful with those sample bottles—just drew 'em.",
    "chem_5": "Water chemistry's looking textbook this shift.",

    # Visitor (6)
    "vis_0": "Man, pictures really don't do these domes justice.",
    "vis_1": "Hey there! Crazy big facility you guys have got.",
    "vis_2": "First time on a nuclear plant tour—this place is awesome.",
    "vis_3": "You can hear the ocean right from the parking lot!",
    "vis_4": "How many people work out here? Feels like a whole city.",
    "vis_5": "Excuse me—am I allowed to take photos out by the seawall?",
}

# ============================================================================
# PLAYER VOICE LINES (synthesized for all 16 profiles!)
# ============================================================================
PLAYER_LINES = {
    # Player greetings when pressing [E] to talk to an NPC (8)
    "plr_greet_0": "Hey, how's the shift going?",
    "plr_greet_1": "Got a second?",
    "plr_greet_2": "Morning—everything looking good?",
    "plr_greet_3": "Hey there, how's it going?",
    "plr_greet_4": "Mind if I ask how things are running?",
    "plr_greet_5": "Hey—quiet day so far?",
    "plr_greet_6": "What's going on? Everything steady?",
    "plr_greet_7": "Excuse me, how's your shift treating you?",

    # Player taunts when antagonizing an NPC (8)
    "plr_taunt_0": "Hey—get out of my way, pal!",
    "plr_taunt_1": "What are you looking at?!",
    "plr_taunt_2": "Nice hard hat, genius.",
    "plr_taunt_3": "Move it before I move you.",
    "plr_taunt_4": "You always stand around doing nothing?",
    "plr_taunt_5": "Watch it—you're blocking the whole walkway.",
    "plr_taunt_6": "Got a problem, or are you just staring?",
    "plr_taunt_7": "Yeah, keep walking, buddy.",

    # Player hurt / knocked down reactions (4)
    "plr_hurt_0": "Oof—watch it!",
    "plr_hurt_1": "Agh, that hurt!",
    "plr_hurt_2": "Whoa—ugh!",
    "plr_hurt_3": "Damn, took a hard hit!",

    # Player arrest reactions (4)
    "plr_arrest_0": "Whoa, easy with the cuffs!",
    "plr_arrest_1": "Alright, alright, I'm not resisting!",
    "plr_arrest_2": "Hey, this is a misunderstanding!",
    "plr_arrest_3": "Okay, okay—hands are up, take it easy!",

    # Player cell cooperation (3)
    "plr_coop_0": "Look, I'm cooperating—how long is this gonna take?",
    "plr_coop_1": "I'm staying put, alright? Just call the lieutenant.",
    "plr_coop_2": "I'll keep it quiet in here. Can we speed this up?",

    # Player bar rattling (3)
    "plr_bars_0": "Hey! Anyone out there? Let me out!",
    "plr_bars_1": "Come on, how much longer do I have to wait?",
    "plr_bars_2": "Hey, Officer! My timer's gotta be almost up!",
}

ALL_LINES = {}
ALL_LINES.update(UNIVERSAL_LINES)
ALL_LINES.update(ROLE_LINES)
ALL_LINES.update(PLAYER_LINES)

# Studio voice mastering filter:
# - 80Hz highpass removes low rumble
# - Gentle warmth (+1.5dB @ 180Hz) & crisp presence (+1.5dB @ 3.2kHz)
# - Soft silence trim at -55dB (never clips soft consonants!)
# - Dynamic loudness normalization so every line is clear and even
# - 12ms fade-in to eliminate any start click
FFMPEG_AF = (
    "highpass=f=80,"
    "equalizer=f=180:t=q:w=1.2:g=1.5,"
    "equalizer=f=3200:t=q:w=1.4:g=1.5,"
    "silenceremove=start_periods=1:start_duration=0:start_threshold=-55dB:detection=rms,"
    "dynaudnorm=f=150:g=11:p=0.92:m=6,"
    "afade=t=in:st=0:d=0.012"
)


async def synth_one(sem, profile, line_id, text, tmp_dir, stats, force=False):
    out_wav = os.path.join(OUT_DIR, f"{profile}_{line_id}.wav")
    if not force and os.path.exists(out_wav) and os.path.getsize(out_wav) > 4096:
        stats["skip"] += 1
        return
    voice_name = VOICES[profile][0]
    rate = rate_for_line(profile, line_id)
    mp3_path = os.path.join(tmp_dir, f"{profile}_{line_id}.mp3")
    async with sem:
        for attempt in range(4):
            try:
                # Zero pitch shifting (+0Hz) preserves pure natural human formants
                comm = edge_tts.Communicate(text, voice_name, rate=rate, pitch="+0Hz")
                await comm.save(mp3_path)
                r = subprocess.run(
                    [
                        "ffmpeg", "-y", "-loglevel", "error",
                        "-i", mp3_path,
                        "-ac", "1", "-ar", "44100", "-sample_fmt", "s16",
                        "-af", FFMPEG_AF,
                        out_wav,
                    ],
                    capture_output=True,
                )
                if r.returncode == 0 and os.path.exists(out_wav) and os.path.getsize(out_wav) > 2048:
                    stats["ok"] += 1
                    break
            except Exception as e:
                if attempt == 3:
                    stats["fail"] += 1
                    print(f"FAIL {profile}_{line_id}: {e}", flush=True)
                await asyncio.sleep(0.5 * (attempt + 1))
        if os.path.exists(mp3_path):
            try:
                os.remove(mp3_path)
            except OSError:
                pass
        done = stats["ok"] + stats["skip"] + stats["fail"]
        if done % 100 == 0 or done == stats["total"]:
            print(
                f"  progress: {done}/{stats['total']} (new={stats['ok']} skip={stats['skip']} fail={stats['fail']})",
                flush=True,
            )


async def main():
    force = "--force" in sys.argv
    t0 = time.time()
    jobs = []
    for line_id, text in ALL_LINES.items():
        for prof in ALL_PROFILES:
            jobs.append((prof, line_id, text))
    stats = {"ok": 0, "skip": 0, "fail": 0, "total": len(jobs)}
    print(
        f"Generating {len(jobs)} natural 44.1kHz neural voice clips across {len(ALL_PROFILES)} distinct human voices "
        f"({len(ALL_LINES)} unique lines, force={force})...",
        flush=True,
    )
    sem = asyncio.Semaphore(16)
    with tempfile.TemporaryDirectory() as tmp_dir:
        await asyncio.gather(*(synth_one(sem, p, lid, txt, tmp_dir, stats, force=force) for (p, lid, txt) in jobs))
    manifest = {
        "version": 2,
        "sample_rate": 44100,
        "profiles": ALL_PROFILES,
        "voices": {k: v[0] for k, v in VOICES.items()},
        "lines": ALL_LINES,
        "count": stats["ok"] + stats["skip"],
    }
    with open(os.path.join(OUT_DIR, "voice_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    print(f"Done in {time.time() - t0:.1f}s: new={stats['ok']} skip={stats['skip']} fail={stats['fail']}", flush=True)


if __name__ == "__main__":
    asyncio.run(main())
